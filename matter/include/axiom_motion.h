/* C99 bridge between associated light-hydrogen cells and para-H2 paths.
 * A classical centre of mass has the momentum of both input nuclei.
 * Intramolecular and spin energies are outside this Hamiltonian.
 * This stage has a physical time in fs. PIMC sweeps do not. */
#ifndef AXIOM_MOTION_H
#define AXIOM_MOTION_H
#include "axiom_cryo.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ax_motion ax_motion;
typedef struct ax_motion_frame {
    uint64_t steps;
    double time, box, temperature;         /* fs, A, kinetic K without COM drift */
    double kinetic, potential, heat, work; /* eV, entire system */
    double closest, q6;
    ax_vec momentum; /* u A/fs */
    uint32_t proton[64], electron[64];
    ax_vec position[32], velocity[32], force[32]; /* A, A/fs, eV/A */
} ax_motion_frame;
/* Eight equal cubic H cells with reflecting walls, placed in the octants
 * of one periodic box. Their orientations and local positions are kept.
 * gap in Angstrom separates the original walls before their removal. */
AX_API ax_motion *ax_motion_join(const ax_world *const *cells, const ax_plasma *gas, double gap);
/* Start a separate classical trajectory at the 32 path centroids.
 * All velocities are freshly drawn and rescaled. The paths stay intact. */
AX_API ax_motion *ax_motion_launch(const ax_cryo *sample, double temperature, uint64_t seed);
/* AXKH0001 stores the full dynamical state including velocities, clock,
 * work and accumulated heat. Subsequent bath and volume settings are inputs. */
AX_API size_t ax_motion_save_size(const ax_motion *cloud);
AX_API int ax_motion_save(const ax_motion *cloud, void *out, size_t capacity);
AX_API ax_motion *ax_motion_load(const void *data, size_t length);
AX_API void ax_motion_destroy(ax_motion *cloud);
AX_API int ax_motion_read(const ax_motion *cloud, ax_motion_frame *out);
/* Velocity Verlet, step size [0.01, 0.5] fs. Set tau=0 to isolate.
 * A positive tau enables deterministic relaxation of relative velocities. */
AX_API int ax_motion_run(ax_motion *cloud, uint32_t steps, double dt, double temperature, double tau);
/* Isotropic affine displacement at fixed velocities. Counts potential
 * changes, including the volume-dependent tail correction, as work. */
AX_API int ax_motion_box(ax_motion *cloud, double length);
/* One-based molecule index, velocity increment in A/fs. */
AX_API int ax_motion_kick(ax_motion *cloud, uint32_t molecule, ax_vec delta);
/* Keep positions and labels. Copy each centre to every initial time slice.
 * The path ensemble has no velocity or prior statistics. Equilibrate before
 * taking measurements. Density must already be in [0.018, 0.034] per A^3. */
AX_API ax_cryo *ax_motion_project(const ax_motion *cloud, uint32_t beads, double temperature, uint64_t seed);
#ifdef __cplusplus
}
#endif
#endif
