/* BACKQUALIZER: sceglie all'avvio tra il codice SSE2 di sempre e quello AVX2 (nnet_avx2.c). */
#include <intrin.h>
#include "nnet.h"
#include "cpu_support.h"

#define TABELLA(f) { f##_c, f##_c, f##_avx2, f##_avx2 }
void (*const RNN_COMPUTE_LINEAR_IMPL[OPUS_ARCHMASK + 1])(const LinearLayer *, float *, const float *) = TABELLA(compute_linear);
void (*const RNN_COMPUTE_ACTIVATION_IMPL[OPUS_ARCHMASK + 1])(float *, const float *, int, int) = TABELLA(compute_activation);
void (*const RNN_COMPUTE_CONV2D_IMPL[OPUS_ARCHMASK + 1])(const Conv2dLayer *, float *, float *, const float *, int, int, int) = TABELLA(compute_conv2d);

int rnn_select_arch(void)
{
   int r[4];
   __cpuid(r, 0);
   if (r[0] < 7) return 0;
   __cpuid(r, 1);
   if ((r[2] & (1 << 27)) == 0 || (r[2] & (1 << 28)) == 0 || (_xgetbv(0) & 6) != 6) return 0;   /* OSXSAVE, AVX, registri salvati da Windows */
   __cpuidex(r, 7, 0);
   return (r[1] & (1 << 5)) != 0 ? 2 : 0;
}
