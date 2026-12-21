#pragma once
// Pulisci voce: riduttore di rumore a 6 bande, latenza zero, guadagni condivisi dai due canali (rivelatore su (L+R)/2).
// Modello a scatola nera di un riduttore di rumore commerciale (misure su render offline a 48 kHz, nessun codice
// dell'originale). Generatore delle costanti: gen_consts.py (blocco GENERATED qui sotto); riferimento python: vc_model.py.
//
// Catena per campione:
//   rivelatore (mid): 6 bande = passa-alto Butterworth 3 ord. a fc/10^0.2 + passa-basso 3 ord. a fc*10^0.2
//   per banda: inviluppo di picco (attacco istantaneo, rilascio tR), soglia fissa T_k; se aperta impara il livello N_k
//   ogni K campioni (16 a 48 kHz): bersaglio della profondita' a cancello chiuso Vt_k (accoppiamento tra bande X e
//   apertura globale G), Vc_k segue Vt_k (1 polo lineare, ~2 s); guadagno V_k = 1-(1-Vc)u se aperta, Vc se chiusa
//   uscita, ogni canale: pre-filtro (2 allpass, oppure i filtri di bordo con Riduzione > 0) e 18 sezioni
//   y = x + (V_{j/3} - 1) * BP_j(x) con BP_j passa-banda RBJ a picco 0 dB.
// Riduzione 0 % = comportamento misurato (controllo di riduzione dell'originale a 0) esatto. Riduzione > 0: (a) pre-filtro =
// filtri di bordo misurati con il controllo dell'originale a Riduzione/2 (griglia 0.05, dissolvenza lineare tra due filtri vicini, tutti sempre in funzione); (b) profondita'
// a cancello chiuso elevata a potenza E = 1 + 2*Riduzione (estensione nostra, non misurata: a 100 % il fondo arriva a ~-31 dB).
// Incluso da AuditionEffects.h.

namespace AuditionFx
{
    class VoiceClean : public EffectBase
    {
    public:
        explicit VoiceClean (const Info& i) : EffectBase (i)
        {
            amount  = addFloat ("amount", "Riduzione",          0.0f, 100.0f, 0.0f, "%", 0);
            outGain = addFloat ("gain",   "Guadagno di output", -24.0f, 12.0f, 0.0f, "dB", 1);
            listen  = addBool  ("delta",  "Ascolta rimosso", false);
        }

        // GENERATED-BEGIN
        // ---- costanti misurate a 48 kHz (generate da gen_consts.py, non modificare a mano) ----
        static constexpr double k_tA = 1e-06;
        static constexpr double k_tR = 0.004543943061737782;
        static constexpr double k_u0 = 0.7928683774719228;
        static constexpr double k_uc = 0.40546388395493965;
        static constexpr double k_ua = 1.5207174030120414;
        static constexpr double k_tnu = 1.2256361111742378;
        static constexpr double k_tnd = 0.34575974713977864;
        static constexpr double k_h1 = 0.855269245017715;
        static constexpr double k_h2 = 10.912471872929055;
        static constexpr double k_Dmax = 9.72715965717515;
        static constexpr double k_taa = 0.8039768103039688;
        static constexpr double k_tgu = 0.5220965347089235;
        static constexpr double k_tgd = 26.501753690055672;
        static constexpr double k_s1 = 0.907349930131616;
        static constexpr double k_Gt = -54.24047782444165;
        static constexpr double k_q = 13.224850767226313;
        static constexpr double k_th = 11.949163497711927;
        static constexpr double k_sth = 2.076545786188369;
        static constexpr double k_ss = 8.47678263551773;
        static constexpr double k_tc = 1.9881197875999377;
        static constexpr double k_tvc = 0.04445749185379401;
        static constexpr double k_tvo = 0.0039811849956708795;
        static constexpr double k_G0 = -200.0;
        static constexpr double k_T[6] = { -82.89150117255328, -82.5659709965084, -81.54076353064134, -81.54296233558286, -80.84110917238627, -78.6182176332505 };
        static constexpr double k_h0[6] = { 2.070571346227525, 1.870151529081724, 1.4432228353065322, 1.004319440773665, 1.2663615478066983, 3.1543235374389553 };
        static constexpr double k_w[6] = { 0.6521872876193027, 4.362235827986634, -0.8321587604989309, 1.4774981078377118, 2.080828430468355, 3.7908141264402313 };
        static constexpr double k_o[6] = { -58.886793860798385, -58.45417549268382, 14.213024004514942, -59.99682510858491, -38.69734509338359, 9.993944682932339 };
        static constexpr double k_N0[6] = { -63.5050692945891, -53.96476717816905, -54.86523461016406, -52.87359971442549, -56.03446955421468, -71.73634923125925 };
        static constexpr double k_V0[6] = { 0.45592194024098326, 0.34339217084105106, 0.3730888568754284, 0.29913451897388427, 0.43186587201459253, 0.46536307088072276 };
        static constexpr int kCtl48 = 16;            // passo del calcolo di controllo (campioni a 48 kHz)
        static constexpr double kExtra = 2.0;          // Riduzione 100 % -> esponente 1 + kExtra
        static constexpr double k_FC[6] = { 60.0, 183.37705629789582, 560.4524129413609, 1712.901894670658, 5235.115119529895, 15999.999999999987 };
        // rivelatori a 48 kHz: per banda 4 sezioni (b0 b1 b2 a0 a1 a2), HP3 poi LP3 (banda 5 senza LP)
        static constexpr double k_DSOS[6][4][6] = {
            { { 0.9950567259277068, -0.9950567259277068, 0.0, 1.0, -0.9950567107910431, 0.0 }, { 1.0, -2.0, 1.0, 1.0, -1.9950322445591617, 0.9950567410643701 }, { 2.381170362355273e-07, 4.762340724710546e-07, 2.381170362355273e-07, 1.0, -0.9876291129212361, 0.0 }, { 1.0, 1.0, 0.0, 1.0, -1.9874756037314858, 0.9876295891553083 } },
            { { 0.9849684732241295, -0.9849684732241295, 0.0, 1.0, -0.9849680454562882, 0.0 }, { 1.0, -2.0, 1.0, 1.0, -1.984741243123575, 0.9849689009919702 }, { 6.6281885218252774e-06, 1.3256377043650555e-05, 6.6281885218252774e-06, 1.0, -0.9626619595221112, 0.0 }, { 1.0, 1.0, 0.0, 1.0, -1.9612550688454817, 0.9626752158991548 } },
            { { 0.9547620904497748, -0.9547620904497748, 0.0, 1.0, -0.9547502472250861, 0.0 }, { 1.0, -2.0, 1.0, 1.0, -1.9526800924554968, 0.9547739336744633 }, { 0.00017550361029670592, 0.00035100722059341183, 0.00017550361029670592, 1.0, -0.8899985245551717, 0.0 }, { 1.0, 1.0, 0.0, 1.0, -1.8775858040466962, 0.890349531775765 } },
            { { 0.8679764317624532, -0.8679764317624532, 0.0, 1.0, -0.8676676818217189, 0.0 }, { 1.0, -2.0, 1.0, 1.0, -1.8496200546966026, 0.8682851817031876 }, { 0.004051090185189339, 0.008102180370378678, 0.004051090185189339, 1.0, -0.6955262132416384, 0.0 }, { 1.0, 1.0, 0.0, 1.0, -1.5971866475866516, 0.7036283936120168 } },
            { { 0.6467031273682284, -0.6467031273682284, 0.0, 1.0, -0.6398524750709451, 0.0 }, { 1.0, -2.0, 1.0, 1.0, -1.501379421701886, 0.6535537796655119 }, { 0.06967964293192154, 0.13935928586384308, 0.06967964293192154, 1.0, -0.24721348756134293, 0.0 }, { 1.0, 1.0, 0.0, 1.0, -0.6460744591693276, 0.3865727734251859 } },
            { { 0.2362648566622279, -0.4725297133244558, 0.2362648566622279, 1.0, -0.12531097881955816, 0.0 }, { 1.0, -1.0, 0.0, 1.0, -0.3324226169733775, 0.34721873450489765 }, { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 }, { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 } }
        };
        static constexpr double k_AP[2][6] = { { 0.9921784829143668, -1.9921170803932344, 1.0, 1.0, -1.9921170803932344, 0.9921784829143668 }, { 0.35011312844926173, 0.6753626453790635, 1.0, 1.0, 0.6753626453790635, 0.35011312844926173 } };
        static constexpr double k_APFQ[2][2] = { { 59.98000000004653, 0.9998800000007665 }, { 16001.999999999998, 0.8994300000000001 } };
        static constexpr double k_BPC[18][6] = {
            { 0.004179099631746816, 0.0, -0.004179099631746816, 1.0, -1.9916126333550066, 0.9916418007365063 },
            { 0.006127942093622437, 0.0, -0.006127942093622437, 1.0, -1.9876828091026681, 0.9877441158127552 },
            { 0.00865025572198351, 0.0, -0.00865025572198351, 1.0, -1.9825707038005698, 0.982699488556033 },
            { 0.0124967056662964, 0.0, -0.0124967056662964, 1.0, -1.974736420977427, 0.9750065886674072 },
            { 0.018059943440106273, 0.0, -0.018059943440106273, 1.0, -1.963314354239927, 0.9638801131197875 },
            { 0.02590535386051085, 0.0, -0.02590535386051085, 1.0, -1.9470073752440031, 0.9481892922789783 },
            { 0.03712999600681613, 0.0, -0.03712999600681613, 1.0, -1.923279824968674, 0.9257400079863677 },
            { 0.053071757412936016, 0.0, -0.053071757412936016, 1.0, -1.8887622730682752, 0.893856485174128 },
            { 0.07530798471469206, 0.0, -0.07530798471469206, 1.0, -1.8389126464356378, 0.849384030570616 },
            { 0.10555670812183232, 0.0, -0.10555670812183232, 1.0, -1.7675773200091962, 0.7888865837563354 },
            { 0.1459005594319709, 0.0, -0.1459005594319709, 1.0, -1.6654395951764207, 0.7081988811360583 },
            { 0.19773710871700306, 0.0, -0.19773710871700306, 1.0, -1.5203307996798587, 0.604525782565994 },
            { 0.2625792888052519, 0.0, -0.2625792888052519, 1.0, -1.3134436340567437, 0.4748414223894963 },
            { 0.3416045417060175, 0.0, -0.3416045417060175, 1.0, -1.0195188540884095, 0.316790916587965 },
            { 0.43902111017872775, 0.0, -0.43902111017872775, 1.0, -0.6113983826530629, 0.1219577796425445 },
            { 0.5653390641114838, 0.0, -0.5653390641114838, 1.0, -0.11061911809627696, -0.13067812822296776 },
            { 0.5361638083176256, 0.0, -0.5361638083176256, 1.0, 0.4638361916823733, -0.07232761663525103 },
            { 0.400192092204258, 0.0, -0.400192092204258, 1.0, 1.0388977710838136, 0.19961581559148397 }
        };
        // filtri di bordo (passa-alto ~60 Hz + mensola/passa-basso ~16 kHz) per controllo dell'originale 0.05, 0.10 ... 0.50 a 48 kHz
        static constexpr double k_BORDER[10][3][6] = {
            { { 0.2759257910327187, 0.616694381238102, 0.8954822986957583, 1.0, 0.5603555550483528, 0.28756029426513385 }, { 1.0, -2.0071069259561067, 1.0071580262686302, 1.0, -0.9652073078500341, -0.026901596246831822 }, { 1.0, -0.9444993626333583, -0.0481568327112953, 1.0, -1.9921015849656076, 0.9921630075459399 } },
            { { 0.1967279215689632, 0.5736812298815291, 0.8122513948863818, 1.0, 0.4438191077971104, 0.2014295459390732 }, { 1.0, -2.00645943032185, 1.0065015991720028, 1.0, -1.012534873516752, 0.020216102388865217 }, { 1.0, -0.9875448872578108, -0.0059187318474131665, 1.0, -1.99211156399861, 0.9921729871001629 } },
            { { 0.09912313313774467, 0.5355318565779812, 0.7473546699055443, 1.0, 0.3285189505092861, 0.07100478488756524 }, { 1.0, -2.0058704337589415, 1.0059052255039358, 1.0, -1.9921085817977269, 0.9921700562772124 }, { 1.0, -1.9940753471654507, 0.9940755077516384, 1.0, -1.992152978887641, 0.9921531962990563 } },
            { { -0.04120810475089262, 0.48571632121909675, 0.7125583863953843, 1.0, -0.20363061063893606, -0.01885944610819957 }, { 1.0, -2.005334372234154, 1.0053630851507511, 1.0, -0.4933434818588414, -0.4949193697431522 }, { 1.0, -0.9999280304385804, 0.005263263900251013, 1.0, -1.9921137342471882, 0.9921751880540799 } },
            { { -0.02120701455904985, 0.5307205408319495, 0.6591479032606068, 1.0, -0.18932776134673512, -0.019332698319983244 }, { 1.0, -2.0045499398865023, 1.0045708290653332, 1.0, -0.5182551419547983, -0.46983709688410324 }, { 1.0, -1.0106451749374439, 0.015150188287663801, 1.0, -1.9918513030061267, 0.9919169461705352 } },
            { { -0.010833079454065754, 0.5525345229289129, 0.6259897213461717, 1.0, -0.20149708217435053, -0.013701820396266036 }, { 1.0, -2.0038145252884783, 1.0038292247900586, 1.0, -0.5421421656909386, -0.44595267025478746 }, { 1.0, -1.0357263609467662, 0.039418485891565685, 1.0, -1.9917233382580297, 0.9917911404413191 } },
            { { -0.005474966231612762, 0.5607090798426408, 0.6030938950219753, 1.0, -0.23172016291649955, -0.004617797885190094 }, { 1.0, -2.003253666937165, 1.003264299449308, 1.0, -0.5657080467670206, -0.4221879530885675 }, { 1.0, -1.0712347435280178, 0.07428376523955732, 1.0, -1.9914673897981228, 0.991539473817078 } },
            { { -0.0027353843742750706, 0.5610171126922323, 0.5857643194212383, 1.0, -0.2968708172712375, 0.010625316380302756 }, { 1.0, -2.002765940710156, 1.0027736523867001, 1.0, -0.5885429852074264, -0.39918250101773034 }, { 1.0, -1.136684589522051, 0.13910174742797796, 1.0, -1.991209450178621, 0.9912860406910863 } },
            { { -0.0013552651890092167, 0.5568682334931163, 0.5719692076826948, 1.0, -0.5232804217183031, 0.0544216011635783 }, { 1.0, -2.002316904022484, 1.0023223329993498, 1.0, -0.6070615468823982, -0.38061587847940365 }, { 1.0, -1.3572332193906589, 0.3587515368528449, 1.0, -1.9910891013708225, 0.9911679726552047 } },
            { { -0.0005450133340573533, 0.5499903446640765, 0.5604224464957833, 1.0, 0.1947967974751432, -0.06191421596617794 }, { 1.0, -2.001960736847621, 1.0019646486335756, 1.0, -1.990792085017055, 0.9908758338168402 }, { 1.0, -1.9978899390052103, 0.9978901682563596, 1.0, -1.9908130211487531, 0.9908141571976995 } }
        };
        static constexpr double k_BPFQ[18][2] = {
            { 41.3447149044583, 0.6448000000011461 },
            { 60.000000000047386, 0.636900000000503 },
            { 87.07279777659994, 0.6531000000001227 },
            { 126.3612018773682, 0.6535000000000232 },
            { 183.37705629791213, 0.6525000000000581 },
            { 266.1192223315195, 0.6547999999999711 },
            { 386.1957538422439, 0.6551999999999866 },
            { 560.4524129413569, 0.6538999999999954 },
            { 813.3359935906927, 0.6524000000000014 },
            { 1180.3240082389814, 0.6519999999999998 },
            { 1712.9018946706585, 0.6508000000000003 },
            { 2485.7860047630816, 0.648499999999999 },
            { 3607.4057018099656, 0.6387000000000003 },
            { 5235.115119529896, 0.6099 },
            { 7597.268668999365, 0.5357 },
            { 11025.257307835936, 0.38130000000000003 },
            { 15999.999999999989, 0.3745999999999999 },
            { 20000.0, 0.37470000000000003 }
        };
        // GENERATED-END

        static constexpr int numBands = 6, numPre = 11;
        static constexpr double paramSmoothS = 0.05;   // scorrimento dei controlli (s)

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr > 0.0 ? sr : 48000.0;
            setLatencySamples (0);
            design (sampleRate);
            auto tc = [this] (double sec) { return 1.0 - std::exp (-1.0 / (jmax (sec, 1.0e-7) * sampleRate)); };
            aA = tc (k_tA); aR = tc (k_tR); anu = tc (k_tnu); and_ = tc (k_tnd); aa = tc (k_taa);
            agu = tc (k_tgu); agd = tc (k_tgd); ac = tc (k_tc); avc = tc (k_tvc); avo = tc (k_tvo);
            sth = jmax (std::abs (k_sth), 1.0e-3); ss = jmax (std::abs (k_ss), 1.0e-3);
            ctlK = jmax (1, (int) std::lround (kCtl48 * sampleRate / 48000.0));
            gu = 1.0 - std::pow (1.0 - agu, (double) ctlK);
            gd = 1.0 - std::pow (1.0 - agd, (double) ctlK);
            for (int k = 0; k < numBands; ++k) Tp[k] = std::pow (10.0, k_T[k] / 10.0);
            aSm = tc (paramSmoothS);
            resetState();
            first = true;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0) return;
            ScopedNoDenormals noDenormals;
            // valori dei controlli: al primo blocco si parte gia' dal valore richiesto (render uguale al modello python)
            const double rT = jlimit (0.0, 100.0, (double) amount->get()) / 100.0;
            const double gT = std::pow (10.0, (double) outGain->get() / 20.0);
            const double dT = listen->get() ? 1.0 : 0.0;
            if (first) { rS = rT; gS = gT; dS = dT; first = false; }
            float* d[2] = { b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr };
            int openMaskBlock = 0;
            for (int i = 0; i < n; ++i)
            {
                rS += aSm * (rT - rS); if (std::abs (rS - rT) < 1.0e-9) rS = rT;
                gS += aSm * (gT - gS); if (std::abs (gS - gT) < 1.0e-9) gS = gT;
                dS += aSm * (dT - dS); if (std::abs (dS - dT) < 1.0e-9) dS = dT;
                double xin[2];
                for (int c = 0; c < nc; ++c)
                {
                    const double v = (double) d[c][i];
                    xin[c] = std::isfinite (v) ? v : 0.0;   // ingresso non finito -> silenzio
                }
                const double mid = nc > 1 ? 0.5 * (xin[0] + xin[1]) : xin[0];
                openMaskBlock |= gainStep (mid, 1.0 + kExtra * rS);

                // pre-filtro: dissolvenza tra due punti vicini della griglia (Riduzione 0..100 % -> controllo dell'originale 0..0.5)
                const double pos = rS * 10.0;
                const int i0 = jmin ((int) std::floor (pos), numPre - 2);
                const double f = pos - (double) i0;
                for (int c = 0; c < nc; ++c)
                {
                    auto& s = ch[c];
                    double pre[numPre];
                    for (int g = 0; g < numPre; ++g)
                    {
                        double v = xin[c];
                        for (int q = 0; q < 3; ++q)
                        {
                            const double* cf = preC[g][q];
                            double* z = s.zPre[g][q];
                            const double o = cf[0] * v + z[0];
                            z[0] = cf[1] * v - cf[4] * o + z[1];
                            z[1] = cf[2] * v - cf[5] * o;
                            v = o;
                        }
                        pre[g] = v;
                    }
                    double v = pre[i0] + f * (pre[i0 + 1] - pre[i0]);
                    const double va = v;
                    for (int j = 0; j < 18; ++j)
                    {
                        const double* cf = bpc[j];
                        double* z = s.zBp[j];
                        const double bp = cf[0] * v + z[0];
                        z[0] = -cf[4] * bp + z[1];
                        z[1] = cf[2] * v - cf[5] * bp;
                        v = v + (V[j / 3] - 1.0) * bp;
                    }
                    d[c][i] = (float) (gS * ((1.0 - dS) * v + dS * (va - v)));
                }
            }
            // misure per l'interfaccia: guadagno di ogni banda (dB) e bande aperte
            float minDb = 0.0f;
            for (int k = 0; k < numBands; ++k)
            {
                const float db = (float) (20.0 * std::log10 (jmax (V[k], 1.0e-6)));
                bandDb[k].store (db, std::memory_order_relaxed);
                minDb = jmin (minDb, db);
            }
            openMask.store (openMaskBlock, std::memory_order_relaxed);
            meterA = minDb;                                   // riduzione massima tra le bande (dB, negativa)
            int nOpen = 0;
            for (int k = 0; k < numBands; ++k) nOpen += (openMaskBlock >> k) & 1;
            meterB = (float) nOpen;                           // bande con voce nel blocco
            sanitize();
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        /** Risposta in ampiezza (dB) a 48 kHz con i guadagni di banda vLin[6] e la Riduzione r (0..1): solo per il grafico. */
        static double responseDb (double hz, const double* vLin, double r)
        {
            const double w = MathConstants<double>::twoPi * jlimit (1.0, 23900.0, hz) / 48000.0;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
            auto bq = [&] (const double* c) { return (c[0] + c[1] * z1 + c[2] * z2) / (c[3] + c[4] * z1 + c[5] * z2); };
            const double pos = jlimit (0.0, 1.0, r) * 10.0;
            const int i0 = jmin ((int) std::floor (pos), numPre - 2);
            const double f = pos - (double) i0;
            auto pre = [&] (int g)
            {
                std::complex<double> h (1.0, 0.0);
                if (g == 0) { h = bq (k_AP[0]) * bq (k_AP[1]); }
                else for (int q = 0; q < 3; ++q) h *= bq (k_BORDER[g - 1][q]);
                return h;
            };
            std::complex<double> h = (1.0 - f) * pre (i0) + f * pre (i0 + 1);
            for (int j = 0; j < 18; ++j) h *= 1.0 + (vLin[j / 3] - 1.0) * bq (k_BPC[j]);
            return 20.0 * std::log10 (jmax (std::abs (h), 1.0e-9));
        }

        AudioParameterFloat *amount, *outGain;
        AudioParameterBool* listen;
        std::atomic<float> bandDb[numBands] {};   // guadagno attuale di ogni banda (dB)
        std::atomic<int> openMask { 0 };          // bit k = banda k aperta (voce) nell'ultimo blocco

    private:
        struct Chan
        {
            double zPre[numPre][3][2] {};   // pre-filtri (allpass / bordo), TDF2
            double zBp[18][2] {};           // passa-banda delle 18 sezioni
        };

        /** Progetta i filtri: a 48 kHz le tabelle misurate, altrimenti RBJ dalle f/Q ricavate, Butterworth bilineare per i
            rivelatori e filtri di bordo trasformati con z^-1 -> (a + z^-1)/(1 + a z^-1) (1 kHz resta fermo). */
        void design (double sr)
        {
            auto set = [] (double* dst, const double* src) { for (int q = 0; q < 6; ++q) dst[q] = src[q]; };
            const bool exact = std::abs (sr - 48000.0) < 1.0e-6;
            const double lim = 0.45 * sr, pi = MathConstants<double>::pi;
            for (int g = 0; g < numPre; ++g) for (int q = 0; q < 3; ++q) { const double id[6] { 1, 0, 0, 1, 0, 0 }; set (preC[g][q], id); }
            if (exact)
            {
                for (int k = 0; k < numBands; ++k) for (int q = 0; q < 4; ++q) set (dsos[k][q], k_DSOS[k][q]);
                for (int q = 0; q < 2; ++q) set (preC[0][q], k_AP[q]);
                for (int j = 0; j < 18; ++j) set (bpc[j], k_BPC[j]);
                for (int g = 0; g < 10; ++g) for (int q = 0; q < 3; ++q) set (preC[g + 1][q], k_BORDER[g][q]);
                return;
            }
            auto bw3 = [&] (double fc, bool high, double* s1, double* s2)
            {
                const double K = std::tan (pi * fc / sr), nrm = 1.0 / (1.0 + K + K * K);
                if (high) { const double a[6] { 1.0 / (K + 1.0), -1.0 / (K + 1.0), 0.0, 1.0, (K - 1.0) / (K + 1.0), 0.0 }; set (s1, a); }
                else      { const double a[6] { K / (K + 1.0), K / (K + 1.0), 0.0, 1.0, (K - 1.0) / (K + 1.0), 0.0 }; set (s1, a); }
                if (high) { const double a[6] { nrm, -2.0 * nrm, nrm, 1.0, 2.0 * (K * K - 1.0) * nrm, (1.0 - K + K * K) * nrm }; set (s2, a); }
                else      { const double a[6] { K * K * nrm, 2.0 * K * K * nrm, K * K * nrm, 1.0, 2.0 * (K * K - 1.0) * nrm, (1.0 - K + K * K) * nrm }; set (s2, a); }
            };
            for (int k = 0; k < numBands; ++k)
            {
                const double fl = jmin (k_FC[k] * std::pow (10.0, -0.2), lim), fh = k_FC[k] * std::pow (10.0, 0.2);
                bw3 (fl, true, dsos[k][0], dsos[k][1]);
                if (fh < 0.49 * sr) bw3 (fh, false, dsos[k][2], dsos[k][3]);
                else { const double id[6] { 1, 0, 0, 1, 0, 0 }; set (dsos[k][2], id); set (dsos[k][3], id); }
            }
            for (int q = 0; q < 2; ++q)
            {
                const double w = 2.0 * pi * jmin (k_APFQ[q][0], lim) / sr, al = std::sin (w) / (2.0 * k_APFQ[q][1]), a0 = 1.0 + al;
                const double a[6] { (1.0 - al) / a0, -2.0 * std::cos (w) / a0, (1.0 + al) / a0, 1.0, -2.0 * std::cos (w) / a0, (1.0 - al) / a0 };
                set (preC[0][q], a);
            }
            for (int j = 0; j < 18; ++j)
            {
                const double w = 2.0 * pi * jmin (k_BPFQ[j][0], lim) / sr, al = std::sin (w) / (2.0 * k_BPFQ[j][1]), a0 = 1.0 + al;
                const double a[6] { al / a0, 0.0, -al / a0, 1.0, -2.0 * std::cos (w) / a0, (1.0 - al) / a0 };
                set (bpc[j], a);
            }
            const double rr = std::tan (pi * warpF0 / 48000.0) / std::tan (pi * warpF0 / sr), wa = (1.0 - rr) / (1.0 + rr);
            for (int g = 0; g < 10; ++g)
                for (int q = 0; q < 3; ++q)
                {
                    const double* s = k_BORDER[g][q];
                    auto m = [wa] (double c0, double c1, double c2, double* o)
                    {
                        o[0] = c0 + c1 * wa + c2 * wa * wa;
                        o[1] = 2.0 * wa * c0 + c1 * (1.0 + wa * wa) + 2.0 * wa * c2;
                        o[2] = c0 * wa * wa + c1 * wa + c2;
                    };
                    double nb[3], dn[3];
                    m (s[0], s[1], s[2], nb); m (s[3], s[4], s[5], dn);
                    const double a[6] { nb[0] / dn[0], nb[1] / dn[0], nb[2] / dn[0], 1.0, dn[1] / dn[0], dn[2] / dn[0] };
                    set (preC[g + 1][q], a);
                }
        }

        void resetState()
        {
            for (auto& bnd : zDet) for (auto& s : bnd) s[0] = s[1] = 0.0;
            for (int k = 0; k < numBands; ++k)
            {
                P[k] = 0.0; N[k] = k_N0[k]; Vc[k] = k_V0[k]; V[k] = 1.0; A[k] = 0.0; Ld[k] = -300.0; Vtg[k] = k_V0[k];
                bandDb[k].store (0.0f, std::memory_order_relaxed);
            }
            G = k_G0; runmax = -300.0; anyK = false; ctr = 0;
            for (auto& c : ch) c = {};
        }

        /** Un campione del calcolatore dei guadagni (come _gains di vc_model.py). Restituisce le bande aperte (bit). */
        int gainStep (double x, double E)
        {
            double Lmax = -300.0;
            bool anyOpen = false;
            int mask = 0;
            for (int k = 0; k < numBands; ++k)
            {
                double v = x;
                for (int q = 0; q < 4; ++q)
                {
                    const double* c = dsos[k][q];
                    double* z = zDet[k][q];
                    const double o = c[0] * v + z[0];
                    z[0] = c[1] * v - c[4] * o + z[1];
                    z[1] = c[2] * v - c[5] * o;
                    v = o;
                }
                const double av = std::abs (v);
                double e = std::sqrt (P[k]);   // inviluppo di picco: attacco quasi istantaneo, rilascio esponenziale
                if (av > e) e += aA * (av - e);
                else        e -= aR * e;
                P[k] = e * e;
                if (P[k] > Tp[k])
                {
                    const double L = 10.0 * std::log10 (P[k]);
                    Ld[k] = L; anyOpen = true; mask |= 1 << k;
                    if (L > N[k]) N[k] += anu * (L - N[k]);
                    else          N[k] += and_ * (L - N[k]);
                    A[k] += aa * (1.0 - A[k]);
                    if (L > Lmax) Lmax = L;
                }
                else Ld[k] = -300.0;
            }
            if (anyOpen)
            {
                anyK = true;
                if (Lmax > runmax) runmax = Lmax;
            }
            if (++ctr >= ctlK)   // passo di controllo: campione i con i % K == K-1
            {
                ctr = 0;
                if (anyK)
                {
                    if (runmax > G) G += gu * (runmax - G);
                    else            G += gd * (runmax - G);
                }
                anyK = false; runmax = -300.0;
                double sh = k_s1 * (G - k_Gt);
                if (sh < 0.0) sh = 0.0;
                double sw = 0.0;
                for (int k = 0; k < numBands; ++k) sw += k_w[k] * A[k] / (1.0 + std::exp (-(N[k] - k_T[k] - k_o[k]) / ss));
                const double zz = (sw - k_th) / sth;
                const double X = zz > 30.0 ? k_q * zz * sth : k_q * sth * std::log1p (std::exp (zz));
                for (int k = 0; k < numBands; ++k)
                {
                    double hd = -(k_h0[k] + k_h1 * (std::exp ((N[k] - k_T[k]) / k_h2) - 1.0)) - X + sh;
                    if (hd > 0.0) hd = 0.0;
                    if (hd < -k_Dmax) hd = -k_Dmax;
                    Vtg[k] = std::pow (10.0, hd / 20.0);
                }
            }
            for (int k = 0; k < numBands; ++k)
            {
                Vc[k] += ac * (Vtg[k] - Vc[k]);
                double vce = Vc[k];
                if (E != 1.0) vce = std::exp (E * std::log (jmax (vce, 1.0e-9)));   // Riduzione: profondita' a potenza E
                double tg;
                if (Ld[k] > -299.0)
                {
                    const double r = std::pow (10.0, (Ld[k] - k_T[k]) / 10.0);
                    const double u = k_u0 / (1.0 + k_uc * (std::pow (r, k_ua) - 1.0));
                    tg = 1.0 - (1.0 - vce) * u;
                }
                else tg = vce;
                if (tg < V[k]) V[k] += avc * (tg - V[k]);
                else           V[k] += avo * (tg - V[k]);
            }
            return mask;
        }

        void sanitize()
        {
            bool bad = ! std::isfinite (G);
            for (int k = 0; k < numBands; ++k)
                bad = bad || ! std::isfinite (P[k]) || ! std::isfinite (N[k]) || ! std::isfinite (Vc[k]) || ! std::isfinite (V[k])
                          || ! std::isfinite (A[k]) || ! std::isfinite (Vtg[k]);
            for (auto& bnd : zDet) for (auto& s : bnd) bad = bad || ! std::isfinite (s[0]) || ! std::isfinite (s[1]);
            for (auto& c : ch)
            {
                for (auto& g : c.zPre) for (auto& s : g) bad = bad || ! std::isfinite (s[0]) || ! std::isfinite (s[1]);
                for (auto& s : c.zBp) bad = bad || ! std::isfinite (s[0]) || ! std::isfinite (s[1]);
            }
            if (bad) resetState();
        }

        static constexpr double warpF0 = 1000.0;   // frequenza fissa nel trasporto dei filtri di bordo ad altre frequenze

        double sampleRate = 48000.0;
        double aA = 0, aR = 0, anu = 0, and_ = 0, aa = 0, agu = 0, agd = 0, ac = 0, avc = 0, avo = 0, gu = 0, gd = 0, sth = 1, ss = 1;
        double aSm = 0.0, rS = 0.0, gS = 1.0, dS = 0.0;
        bool first = true;
        int ctlK = 16, ctr = 0;
        double dsos[numBands][4][6] {}, preC[numPre][3][6] {}, bpc[18][6] {};
        double zDet[numBands][4][2] {};
        double Tp[numBands] {}, P[numBands] {}, N[numBands] {}, Vc[numBands] {}, V[numBands] {}, A[numBands] {}, Ld[numBands] {}, Vtg[numBands] {};
        double G = -200.0, runmax = -300.0;
        bool anyK = false;
        Chan ch[2];
    };
}
