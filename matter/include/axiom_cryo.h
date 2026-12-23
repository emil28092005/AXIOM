/* AXIOM 1.0. Canonical ensemble of 32 para-H2 molecules in a periodic cube.
 * Monte Carlo sweeps have no elapsed real-time interpretation. Use separate
 * contexts for independent simulations. Lengths in Angstrom, E/k_B in K. */
#ifndef AXIOM_CRYO_H
#define AXIOM_CRYO_H
#include "axiom.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { AX_CELLS = 8, AX_MOLECULES = 32, AX_MAX_BEADS = 256, AX_CRYO_BINS = 72 };
typedef struct ax_cryo ax_cryo;
typedef struct ax_cryo_config {
    uint32_t beads, fcc; /* 1 (classical) or 8,16,...,256. fcc=0 gives random sites. */
    uint64_t seed;
    double density, temperature; /* molecules/A^3 and K */
} ax_cryo_config;
typedef struct ax_sample {
    uint64_t sweeps;
    uint32_t beads, traced;
    double box, temperature, kinetic_K, potential_K, pressure_MPa, thermo_K;
    double radius_A, bragg, moves, bridges;
    /* Global proton numbers of each input molecule. Captured electron
     * numbers label the prior gas events, not distinguishable spin states. */
    uint32_t proton[64], electron[64];
    ax_vec centroid[32], bead[32];
    double rdf[72]; /* bins from 0 to box/2 */
    double q6;      /* global, using 12 nearest centroid neighbours */
} ax_sample;
/* Provide 8 different neutral light H worlds of 8 sites (IDs 1..8), each
 * with four H2 molecules. An optional parallel array of gas inventories
 * adds electron capture labels. Pass NULL, NULL for an unlabelled sample.
 * The sources are copied as labels. Spatial coordinates are initialized
 * anew following external preparation at fixed density and J=0. */
AX_API ax_cryo *ax_cryo_create(const ax_cryo_config *cfg, const ax_world *const *cells, const ax_plasma *gas);
AX_API void ax_cryo_destroy(ax_cryo *q);
AX_API int ax_cryo_configuration(const ax_cryo *q, ax_cryo_config *cfg);
/* AXQH0001 stores the full unwrapped rings, counters, generator and labels. */
AX_API size_t ax_cryo_save_size(const ax_cryo *q);
AX_API int ax_cryo_save(const ax_cryo *q, void *out, size_t capacity);
AX_API ax_cryo *ax_cryo_load(const void *data, size_t length);
/* After a temperature change the same paths are retained for equilibration. */
AX_API int ax_cryo_bath(ax_cryo *q, double temperature);
/* Double the imaginary-time grid, retaining every original point. New
 * midpoints use free bridges with core exclusion. Re-equilibrate afterwards. */
AX_API int ax_cryo_refine(ax_cryo *q);
AX_API int ax_cryo_run(ax_cryo *q, uint32_t sweeps);
/* Bounded NPT calculation. Each path sweep is followed by a trial in
 * log(V). The molecular number density stays within [0.018,0.034]/A^3.
 * Results describe this call only. Large numbers of limited proposals
 * indicate that the box range may influence the result. */
typedef struct ax_volume_stats {
    uint32_t accepted, limited;
    double mean_volume_A3, variance_volume_A6;
} ax_volume_stats;
AX_API int ax_cryo_isobaric(ax_cryo *q, uint32_t sweeps, double MPa, double log_half_width,
                            ax_volume_stats *stats);
/* Keep positions, labels and temperature. Start a new independent random
 * stream and reset the measurement counters. */
AX_API int ax_cryo_reseed(ax_cryo *q, uint64_t seed);
AX_API int ax_cryo_observe(const ax_cryo *q, ax_sample *out);
/* Equal-time intensity of a finite sample in the primary cube. Wave vectors
 * are expressed in units of 2 pi / L. I = mean_b |sum_j exp(i q r_jb)|^2 / N^2.
 * For integral indices the result is independent of the wrapping convention. */
AX_API int ax_cryo_scatter(const ax_cryo *q, const ax_vec *wave, double *out, uint32_t count);
/* Molecule-major unwrapped paths, capacity >= 32 * beads (in ax_vec). */
AX_API int ax_cryo_read(const ax_cryo *q, ax_vec *out, uint32_t capacity);
#ifdef __cplusplus
}
#endif
#endif
