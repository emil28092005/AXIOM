#ifndef AXIOM_RESPONSE_H
#define AXIOM_RESPONSE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Two synchronized RPMD trajectories. Index 0 is free, 1 receives impulses.
// Single owner per world. Independent worlds can be used concurrently.
// XYZ axes, angstroms, femtoseconds and eV per entire periodic cell.
// Input impulses alone use m/s. All velocity *outputs* use angstrom/fs.
#define AXRP_N 96
#define AXRP_MAX_FS 2048
#define AXRP_MAX_IMPULSES 64
typedef struct axrp_world axrp_world;
typedef struct {
    double x, y, z;
} axrp_vec;
typedef struct {
    uint32_t beads, substeps, elapsed_fs, impulses;
    uint64_t seed;
    axrp_vec box;
    double initial_temperature_K;
    uint32_t input_crc32, traced;
    // Entries 2*i, 2*i+1 identify the two hydrogen atoms of molecule i+1.
    // These arrays are zero for an input without a parents.csv table.
    uint32_t proton[192], electron[192];
    uint64_t chamber_seed[24];
} axrp_info;
typedef struct {
    uint32_t time_fs, molecule;
    axrp_vec delta_m_s;
    double work_eV;
} axrp_impulse;
typedef struct {
    // Kinetic and spring terms belong to the extended ring-polymer
    // Hamiltonian. This kinetic term is NOT the quantum kinetic estimator.
    double kinetic_eV, spring_eV, potential_eV, residual_eV;
    axrp_vec position[AXRP_N], velocity[AXRP_N]; // unwrapped centroids
} axrp_arm;
typedef struct {
    uint32_t time_fs, impulses;
    double work_eV;
    axrp_arm arm[2];
} axrp_frame;

// Open last.axt, isobar.axn, 4K.axp or hot.axp. Use 1, 2, 4 or 8 substeps per fs.
// Pass a positive velocity seed and 1..16 CPU threads. The source remains
// untouched. Both constructors return NULL on failure. Others return 0
// for success or -1 on failure. Error strings are per calling thread.
axrp_world *axrp_open(const char *file, uint64_t seed, int substeps, int threads);
axrp_world *axrp_restore(const char *file, int threads);
void axrp_close(axrp_world *w);
const char *axrp_error(void);
int axrp_describe(const axrp_world *w, axrp_info *out);
int axrp_read(const axrp_world *w, int frame, axrp_frame *out);    // -1 for latest
int axrp_event(const axrp_world *w, int index, axrp_impulse *out); // 0-based
// Impulse on one molecule 1..96, vector magnitude at most 2000 m/s.
// Updates the velocities at the *current* tick. Positions do not jump.
int axrp_kick(axrp_world *w, int molecule, axrp_vec delta_m_s);
int axrp_advance(axrp_world *w, int fs);
// Latest state only, slice=1..P, both buffers must have room for 96 vectors.
int axrp_plane(const axrp_world *w, int arm, int slice, axrp_vec *positions, axrp_vec *velocities);
int axrp_reset(axrp_world *w, uint64_t seed, int substeps);
int axrp_save(const axrp_world *w, const char *new_file); // self-contained .axj, never overwrite
#ifdef __cplusplus
}
#endif
#endif
