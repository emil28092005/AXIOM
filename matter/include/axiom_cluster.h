/* AXIOM 1.0, zero-temperature model of isolated para-H2 clusters.
 * Energies divided by k_B in K, distances in Angstrom. This is a ground
 * state projector, NOT a real-time simulation. Each context is independent. */
#ifndef AXIOM_CLUSTER_H
#define AXIOM_CLUSTER_H
#include "axiom.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ax_cluster ax_cluster;
typedef struct ax_projector {
    uint32_t molecules, population; /* 2..4, 64..4096 */
    uint64_t seed;
    double tau; /* step in inverse kelvin */
} ax_projector;
typedef struct ax_pose {
    ax_vec centre[4]; /* one centre per J=0 molecule */
} ax_pose;
typedef struct ax_estimate {
    uint32_t blocks, warmup, measured, snapshots;
    uint32_t proton[8]; /* pairs; zero if no source world */
    double block_K, mean_K, sem_K, accepted, mean_distance;
    ax_pose example; /* projected sample if snapshots>0 */
} ax_estimate;
enum { AX_PROJECTOR_STEPS = 512, AX_DISTANCE_BINS = 180 };
/* Finite radial mesh, spacing = stride/400 Angstrom. stride 1, 2 or 4. */
AX_API int ax_dimer(uint32_t stride, double *energy_K);
AX_API int ax_para_potential(double r, double *value_K);
/* A non-null source must consist entirely of bound light-hydrogen pairs.
 * The IDs identify the molecules supplied to a separate equilibrium model.
 * The source world is never modified, and may be released after this call. */
AX_API ax_cluster *ax_cluster_create(const ax_projector *config, const ax_world *source);
AX_API void ax_cluster_destroy(ax_cluster *cluster);
AX_API int ax_cluster_run(ax_cluster *cluster, uint32_t blocks);
AX_API int ax_cluster_observe(const ax_cluster *cluster, ax_estimate *out);
/* Snapshot of one descendant-weighted ensemble (population poses). */
AX_API int ax_cluster_poses(const ax_cluster *cluster, ax_pose *out, uint32_t capacity);
/* Relative frequencies, bins [0,0.1), ... [17.9,infinity) Angstrom.
 * Forward-walking estimate of the pair-distance probability distribution. */
AX_API int ax_cluster_distances(const ax_cluster *cluster, double *out, uint32_t capacity);
#ifdef __cplusplus
}
#endif
#endif
