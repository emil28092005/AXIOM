/* Linear acoustic limit of a compressible medium. A fixed rectangular
 * grid and a uniform density and bulk modulus. No shear or thermal modes.
 * Fields are small departures from equilibrium. Cell indices start at 0. */
#ifndef AXIOM_WAVE_H
#define AXIOM_WAVE_H
#include "axiom.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ax_wave ax_wave;
typedef struct ax_wave_config {
    uint32_t width, height, sponge; /* cells. 0 sponge means rigid box */
    double dx_mm, dt_us;
    double density_kg_m3, bulk_MPa;
} ax_wave_config;
typedef struct ax_wave_stats {
    uint64_t steps;
    double time_us, speed_m_s, courant;
    double energy_J_m; /* leapfrog invariant per unit depth, rigid box */
} ax_wave_stats;
/* Use 16..1024 cells per axis. The CFL number c*dt/dx must be <= 1/sqrt(2).
 * The absorbing rim, if any, lies inside this grid. */
AX_API ax_wave *ax_wave_create(const ax_wave_config *cfg);
AX_API void ax_wave_destroy(ax_wave *s);
AX_API int ax_wave_observe(const ax_wave *s, ax_wave_stats *out);
/* Reset time and both fields. Keep solid cells unless clear_walls is 1. */
AX_API int ax_wave_reset(ax_wave *s, int clear_walls);
/* Paint or erase a rigid disk, in cells. Clears both fields and time. */
AX_API int ax_wave_disk(ax_wave *s, double x, double y, double radius, int solid);
/* Superimpose a Mexican hat in pressure, at zero added velocity at the
 * integer time. Use sigma in cells and signed peak pressure in Pa. */
AX_API int ax_wave_pulse(ax_wave *s, double x, double y, double sigma, double pressure_Pa);
/* Optionally record pressure in Pa at (x,y) after each step. Supply space
 * for n doubles, or pass NULL and 0 to advance without a receiver. */
AX_API int ax_wave_advance(ax_wave *s, uint32_t n, uint32_t x, uint32_t y, double *trace, uint32_t capacity);
/* Row-major p(x,y) in Pa and/or solid flags. Capacity in cells. */
AX_API int ax_wave_read(const ax_wave *s, double *pressure, uint8_t *solid, uint32_t capacity);
#ifdef __cplusplus
}
#endif
#endif
