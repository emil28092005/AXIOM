#ifndef AXIOM_LAYERS_96_H
#define AXIOM_LAYERS_96_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// C ABI for the driven, classical 96-centre experiment. One owner per world.
// Distances use A, time uses fs, energies use eV per entire periodic cell.
// Functions returning int return 0 on success and -1 on failure.
#define AX96_COUNT 96
#define AX96_TICKS 240
#define AX96_MAX_PULSES 24
typedef struct ax96_world ax96_world;
typedef struct {
    double x, y, z;
} ax96_vector;
typedef struct {
    ax96_vector box;
    uint32_t proton[192], electron[192], layer[96]; // original layer membership, 1..6
    uint64_t seed;
} ax96_origin;
typedef struct {
    uint32_t time_fs, elapsed_fs, layer;
    int32_t angle_deg;
    uint32_t strength, hcp, fcc, refinement;
    char sequence[8];
    double temperature_K, kinetic_eV, potential_eV, trap_eV, work_eV, heat_eV, drift_eV;
    double dx_A, dy_A, goal_x_A, goal_y_A;
    ax96_vector position[96], velocity[96];
} ax96_frame;

// root contains the input cells and a quench.axp endpoint. A nonzero seed
// starts fresh thermal velocities. Zero reopens drive.axd, if present, or
// starts the default seed 42. A failed constructor returns a null pointer.
ax96_world *ax96_open(const char *root, uint64_t seed);
void ax96_close(ax96_world *world);
const char *ax96_error(void);
int ax96_info(const ax96_world *world, ax96_origin *out);
// Choose a layer (1..6), a direction in degrees (30+60k, -90..210)
// and a trap strength (1, 2 or 3 for 0.05, 0.15 or 0.4 eV/A^2).
int ax96_push(ax96_world *world, int layer, int angle_deg, int strength);
int ax96_steps(ax96_world *world, int ticks); // 10 fs per tick, stops after 240 ticks
// Optional convergence study. Use 0, 1 or 2 for 0.5, 0.25 or 0.125 fs.
int ax96_refined_steps(ax96_world *world, int ticks, int refinement);
// Current pulse (including a pulse with zero elapsed time). All zero before the first.
int ax96_settings(const ax96_world *world, int *layer, int *angle_deg, int *strength);
int ax96_remaining(const ax96_world *world);
int ax96_length(const ax96_world *world);
int ax96_read(const ax96_world *world, int frame, ax96_frame *out); // -1 for latest
int ax96_undo(ax96_world *world);                                   // remove one complete or partial pulse
// Checkpoints contain the whole trajectory and can resume in mid-pulse.
int ax96_save(const ax96_world *world, const char *file);
int ax96_load(ax96_world *world, const char *file);
// Export a new, self-contained AXIOM branch from a completed pulse. Use
// --pack96 DIR --resume to sample the quantum paths of that result.
int ax96_branch(const ax96_world *world, const char *directory);

#ifdef __cplusplus
}
#endif
#endif
