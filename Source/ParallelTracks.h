#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <thread>
#include <immintrin.h>

/** Elaborazione delle tracce su piu' core.
    Il thread audio distribuisce le tracce del blocco (le piu' pesanti per prime) e lavora anche lui;
    i thread di supporto vengono svegliati a ogni blocco e prendono la traccia successiva libera.
    Il thread audio aspetta che siano finite tutte prima di sommarle (sempre nello stesso ordine:
    il risultato e' identico, bit per bit, all'elaborazione su un solo core).

    Biglietto (64 bit): parte alta = numero di lavori del blocco, parte bassa = prossimo indice.
    Ogni lavoro ha poi un "posto" (claims) che si prenota con un confronto-e-scambio legato al numero
    del blocco (generation): un thread in ritardo dal blocco precedente non puo' prendere un lavoro
    del blocco nuovo per sbaglio, e il thread audio puo' eseguire lui un lavoro assegnato a un thread
    di supporto che non e' ancora partito (es. sospeso dal sistema). */
class ParallelTracks
{
public:
    using JobFn = void (*) (void* context, int jobIndex);
    static constexpr int maxJobs = 512;   // oltre: tutto sul thread audio

    ParallelTracks()
    {
        for (auto& c : claims) c.store (1, std::memory_order_relaxed);   // "preso nel blocco 0": mai libero
    }
    ~ParallelTracks() { stop(); }

    /** Message thread. numWorkers = thread di supporto (0 = tutto sul thread audio). */
    void start (int numWorkers, double sampleRate, int blockSize)
    {
        stop();
        for (int i = 0; i < numWorkers; ++i)
        {
            auto w = std::make_unique<Worker> (*this, i);
            w->startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (9)
                                        .withApproximateAudioProcessingTime (juce::jmax (32, blockSize), sampleRate));
            workers.push_back (std::move (w));
        }
    }

    void stop()
    {
        for (auto& w : workers) { w->signalThreadShouldExit(); w->wake.signal(); }
        for (auto& w : workers) w->stopThread (2000);
        workers.clear();
    }

    int numWorkers() const { return (int) workers.size(); }

    /** Thread audio: esegue fn (context, 0..count-1) usando anche i thread di supporto; ritorna a lavoro finito.
        Se dopo maxWaitTicks il lavoro non e' finito, il thread audio esegue lui i lavori non ancora iniziati
        e ritorna false (il chiamante torna per qualche blocco su un solo core). Un lavoro gia' iniziato
        da un thread di supporto va comunque atteso: sta scrivendo nella sua traccia. */
    bool run (int count, JobFn fn, void* context, juce::int64 maxWaitTicks)
    {
        if (count <= 0) return true;
        if (count > maxJobs)
        {
            for (int i = 0; i < count; ++i) fn (context, i);
            return true;
        }

        const auto start = juce::Time::getHighResolutionTicks();
        juce::uint32 g = (generation.load (std::memory_order_relaxed) + 1) & 0x7fffffffu;
        if (g == 0) g = 1;

        // tutto cio' che serve ai lavori va scritto prima di pubblicare il numero del blocco
        jobFn.store (fn, std::memory_order_relaxed);
        jobContext.store (context, std::memory_order_relaxed);
        done.store (0, std::memory_order_relaxed);
        for (int i = 0; i < count; ++i) claims[(size_t) i].store (g * 2, std::memory_order_relaxed);
        generation.store (g, std::memory_order_release);
        ticket.store ((juce::uint64) count << 32, std::memory_order_release);

        const int toWake = juce::jmin ((int) workers.size(), count - 1);
        for (int i = 0; i < toWake; ++i) workers[(size_t) i]->wake.signal();
        work();

        // attesa breve: gli altri finiscono le loro tracce (al massimo la durata di una traccia)
        bool onTime = true, waited = false;
        for (int spins = 0; done.load (std::memory_order_acquire) < count; ++spins)
        {
            if (spins < 2000) { _mm_pause(); continue; }
            if (! waited && juce::Time::getHighResolutionTicks() - start > maxWaitTicks)
            {
                // lavori presi da un thread di supporto ma non ancora iniziati: li fa il thread audio.
                // Solo se ne trova almeno uno il supporto era davvero fermo (un semplice sovraccarico non conta).
                for (int i = 0; i < count; ++i) if (runIfFree (g, i)) onTime = false;
                waited = true;
            }
            std::this_thread::yield();
        }
        return onTime;
    }

private:
    void work()
    {
        for (;;)
        {
            const auto v = ticket.fetch_add (1, std::memory_order_acq_rel);
            const int index = (int) (v & 0xffffffffu), count = (int) (v >> 32);
            if (index >= count) return;
            // letto dopo il biglietto. Un thread in ritardo con un biglietto del blocco vecchio puo' leggere la generazione
            // nuova: allora esegue il lavoro con quell'indice del blocco nuovo (corretto: il CAS su claims garantisce
            // una sola esecuzione per blocco), oppure trova il posto gia' occupato o fuori dal blocco e non fa nulla
            runIfFree (generation.load (std::memory_order_acquire), index);
        }
    }

    /** Esegue il lavoro se e' ancora libero nel blocco g (al massimo una volta per blocco). */
    bool runIfFree (juce::uint32 g, int index)
    {
        if (index < 0 || index >= maxJobs) return false;
        auto expected = g * 2;
        if (! claims[(size_t) index].compare_exchange_strong (expected, g * 2 + 1, std::memory_order_acq_rel))
            return false;
        jobFn.load (std::memory_order_relaxed) (jobContext.load (std::memory_order_relaxed), index);
        done.fetch_add (1, std::memory_order_release);
        return true;
    }

    struct Worker : juce::Thread
    {
        Worker (ParallelTracks& o, int i) : juce::Thread ("BQ traccia " + juce::String (i + 1)), owner (o) {}
        void run() override
        {
            juce::ScopedNoDenormals noDenormals;
            while (! threadShouldExit())
            {
                wake.wait (100);
                if (threadShouldExit()) break;
                owner.work();
            }
        }
        ParallelTracks& owner;
        juce::WaitableEvent wake;
    };

    std::vector<std::unique_ptr<Worker>> workers;
    std::atomic<juce::uint64> ticket { 0 };
    std::atomic<juce::uint32> generation { 0 };
    std::array<std::atomic<juce::uint32>, maxJobs> claims;   // g*2 = libero nel blocco g, g*2+1 = preso
    std::atomic<int> done { 0 };
    std::atomic<JobFn> jobFn { nullptr };
    std::atomic<void*> jobContext { nullptr };
};
