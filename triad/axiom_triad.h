#ifndef AXIOM_TRIAD_H
#define AXIOM_TRIAD_H
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    AXTR_N = 97,
    AXTR_COEFFICIENTS = 4 * AXTR_N + 9 * AXTR_N * AXTR_N,
    AXTR_LEN = 20,
    AXTR_MASS = 0,       /* m[3] in u. 1..4. Set m[2] to zero for H2 alone. */
    AXTR_POSITION = 3,   /* x[3] in angstrom, strictly increasing along one line. */
    AXTR_VELOCITY = 6,   /* v[3] in angstrom/fs. */
    AXTR_DT = 9,         /* Signed time step in fs, abs(dt) <= 0.1. */
    AXTR_STEPS = 10,     /* Integer steps per block, 0..1000000. 0 evaluates forces. */
    AXTR_V = 11,         /* Total potential, eV, zero for separated atoms. */
    AXTR_K = 12,         /* Kinetic energy, eV. */
    AXTR_FORCE = 13,     /* F[3] in eV/angstrom. */
    AXTR_V12 = 16,       /* Isolated pair potentials, not additive in H3. */
    AXTR_V23 = 17,
    AXTR_MOMENTUM = 18,  /* Total momentum in eV fs/angstrom. */
    AXTR_REPEATS = 19    /* Number of blocks. Set by axtr_run. */
};

typedef double axtr_surface[AXTR_COEFFICIENTS];
typedef double axtr_state[AXTR_LEN];

/* Load exactly sizeof(axtr_surface) bytes from a little-endian .bin table.
   Call before using any new table. Returns 1 if structurally valid. */
int axtr_valid(const axtr_surface grid);

/* Supply distinct, double-aligned buffers. 'state' contains the initial
   masses, positions, velocities, dt and steps. On success it receives the
   final state. A non-null 'samples' points to 'count' consecutive states for
   the end of each block. count must be 1..100000. No allocation, no I/O.
   0 = success, 1 = invalid call, 2 = invalid state or outside the model.
   On failure 'state' is unchanged. Discard any partial samples. */
int axtr_run(const axtr_surface grid, axtr_state state, size_t count, axtr_state *samples);

#ifdef __cplusplus
}
#endif
#endif
