// SPDX-License-Identifier: MIT OR Apache-2.0
// C API di DeepFilterNet (libDF, crate "deep_filter", feature "capi").
// Firme riprese da libDF/src/capi.rs. Libreria statica: lib/deep_filter.lib
// (Rust, x86_64-pc-windows-msvc, CRT statico /MT, panic=abort, modello DeepFilterNet3 incluso).
#ifndef DEEP_FILTER_H
#define DEEP_FILTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Stato opaco. */
typedef struct DFState DFState;

/**
 * Crea un'istanza DeepFilterNet (mono, 48 kHz).
 *  - path: percorso di un modello .tar.gz ONNX, oppure NULL / "" per usare il modello
 *          DeepFilterNet3 incorporato nella libreria (patch locale, vedi capi-embedded-model.patch).
 *  - atten_lim: attenuazione massima in dB (es. 100 = nessun limite, 12 = riduzione leggera).
 *  - log_level: NULL (nessun log) oppure "error"/"warn"/"info"/"debug"/"trace".
 * Non thread-safe per istanza; un'istanza per canale. Abort del processo se il modello non si carica.
 * NON chiamare dal thread audio (alloca e carica il modello, ~decine/centinaia di ms).
 */
DFState *df_create(const char *path, float atten_lim, const char *log_level);

/** Dimensione del frame (hop) in campioni: 480 a 48 kHz. */
size_t df_get_frame_length(DFState *st);

/** Prossimo messaggio di log (o NULL). Va liberato con df_free_log_msg(). */
char *df_next_log_msg(DFState *st);
void df_free_log_msg(char *ptr);

/** Cambia l'attenuazione massima in dB (sicuro tra un frame e l'altro). */
void df_set_atten_lim(DFState *st, float lim_db);

/** Beta del post-filter (0 = disattivato, range consigliato 0..0.05). */
void df_set_post_filter_beta(DFState *st, float beta);

/**
 * Elabora un frame di df_get_frame_length() campioni float (scala -1..1).
 * input e output non devono sovrapporsi in modo diverso dall'identita' (stesso buffer non testato: usare buffer distinti).
 * Ritorna l'SNR locale stimato (dB).
 */
float df_process_frame(DFState *st, float *input, float *output);

/** Variante "raw" (spettro in ingresso, gains/coefs in uscita). Normalmente non serve. */
float df_process_frame_raw(DFState *st, float *input, float **out_gains_p, float **out_coefs_p);

/** Libera l'istanza. */
void df_free(DFState *model);

#ifdef __cplusplus
}
#endif

#endif /* DEEP_FILTER_H */
