/* BACKQUALIZER: la rete di RNNoise in AVX2, dal codice C gia' presente in vec_avx.h.
   Va compilato con /arch:AVX2 e chiamato solo se il processore ce l'ha (vedi x86_scelta.c). */
#define RTCD_ARCH avx2
#include "nnet_arch.h"
