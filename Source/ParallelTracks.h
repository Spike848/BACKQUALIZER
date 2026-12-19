#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <immintrin.h>

/** Elaborazione delle tracce su piu' core.
    Il thread audio distribuisce le tracce del blocco (le piu' pesanti per prime) e lavora anche lui;
    i thread di supporto vengono svegliati a ogni blocco e prendono la traccia successiva libera.
    Il thread audio aspetta che siano finite tutte prima di sommarle (sempre nello stesso ordine:
    il risultato e' identico, bit per bit, all'elaborazione su un solo core).

    Biglietto (64 bit): parte alta = numero di lavori del blocco, parte bassa = prossimo indice.
    Un thread in ritardo dal blocco precedente legge numero e indice nello stesso istante, quindi
    non puo' mai prendere un lavoro che non esiste o che e' gia' stato fatto. */
class ParallelTracks
{
public:
    using JobFn = void (*) (void* context, int jobIndex);

    ParallelTracks() = default;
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

    /** Thread audio: esegue fn (context, 0..count-1) usando anche i thread di supporto; ritorna a lavoro finito. */
    void run (int count, JobFn fn, void* context)
    {
        jobFn = fn;
        jobContext = context;
        done.store (0, std::memory_order_relaxed);
        ticket.store ((juce::uint64) count << 32, std::memory_order_release);
        const int toWake = juce::jmin ((int) workers.size(), count - 1);
        for (int i = 0; i < toWake; ++i) workers[(size_t) i]->wake.signal();
        work();
        // attesa breve: gli altri finiscono le loro tracce (al massimo la durata di una traccia)
        for (int spins = 0; done.load (std::memory_order_acquire) < count; ++spins)
        {
            if (spins < 2000) _mm_pause();
            else std::this_thread::yield();
        }
    }

private:
    void work()
    {
        for (;;)
        {
            const auto v = ticket.fetch_add (1, std::memory_order_acq_rel);
            const int index = (int) (v & 0xffffffffu), count = (int) (v >> 32);
            if (index >= count) return;
            jobFn (jobContext, index);
            done.fetch_add (1, std::memory_order_release);
        }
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
    std::atomic<int> done { 0 };
    JobFn jobFn = nullptr;
    void* jobContext = nullptr;
};
