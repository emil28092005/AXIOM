#ifndef AXIOM_VACUUM_H
#define AXIOM_VACUUM_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Translating, fixed-width molecular wave packets in unbounded 3D space.
// One owner per world. Independent worlds can be run concurrently.
// Positions in angstrom, velocities in angstrom/fs, impulse input in m/s.
// Energies are totals divided by k_B (K), not temperatures.
#define AXVC_N 96
#define AXVC_FRAME_FS 20
#define AXVC_MAX_FS 200000
#define AXVC_MAX_HITS 256
typedef struct axvc_world axvc_world;
typedef struct { double x, y, z; } axvc_vec;
typedef struct {
    double sigma_A, first_tau_fs, second_tau_fs;
    uint32_t release_fs, substeps; // 1, 2, 4 or 8 per fs. Twice as many before 500 fs.
} axvc_plan;
typedef struct {
    axvc_plan plan;
    uint32_t elapsed_fs, hits;
    uint32_t proton[192], electron[192]; // Two 1-based original IDs per molecule.
    uint64_t chamber_seed[24];
} axvc_info;
typedef struct {
    uint32_t time_fs, molecule;
    axvc_vec delta_m_s;
    double work_K;
} axvc_hit;
typedef struct {
    uint32_t time_fs, hits, largest, groups, edges, outer; // outer is 1-based
    double kinetic_K, localization_K, potential_K, heat_K, work_K, residual_K, radius_A;
    axvc_vec center, drift, angular; // angular momentum divided by molecular mass
    axvc_vec position[AXVC_N], velocity[AXVC_N];
} axvc_frame;

// Pass NULL plan for the demonstration. release_fs=0 disables cooling.
// open takes a 96-molecule directory containing input/{1,2,3}/origin/.
// Restore loads a self-contained .axu. NULL or -1 signals failure.
axvc_world *axvc_open(const char *folder, const axvc_plan *plan);
axvc_world *axvc_restore(const char *file);
void axvc_close(axvc_world *w);
const char *axvc_error(void);
int axvc_describe(const axvc_world *w, axvc_info *out);
int axvc_read(const axvc_world *w, int frame, axvc_frame *out); // 0-based, -1 latest
int axvc_event(const axvc_world *w, int hit, axvc_hit *out);
int axvc_kick(axvc_world *w, int molecule, axvc_vec delta_m_s); // 1..96, at most 3000 m/s
int axvc_advance(axvc_world *w, int fs); // positive multiple of AXVC_FRAME_FS
// Trim discards future frames and optionally removes kicks at the target.
int axvc_trim(axvc_world *w, int fs, int remove_current_hits);
int axvc_save(const axvc_world *w, const char *new_file); // never overwrite
int axvc_replay(const axvc_world *w); // repeat from frame 0, bitwise check
// Return energy and dW/dR for the active pair potential (K, K/angstrom).
int axvc_pair(const axvc_world *w, double distance_A, double *value, double *derivative);
#ifdef __cplusplus
}
#endif
#endif
