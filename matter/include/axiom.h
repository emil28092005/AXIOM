/* AXIOM 1.0, C99 ABI. No windowing, global state or rendering required.
 * A world belongs to one thread at a time. Separate worlds can run in parallel.
 * Units: Angstrom, fs, eV, K, u. Positions relative to the centre of the box.
 * Functions return AX_OK on success except pointers, sizes & ax_version.
 * Check ax_error() after any error. All returned strings live until the next
 * call on that thread. See examples/ for a complete fixed-step loop. */
#ifndef AXIOM_MATTER_H
#define AXIOM_MATTER_H
#include <stddef.h>
#include <stdint.h>
#if defined(_WIN32)
#ifdef AXIOM_BUILD
#define AX_API __declspec(dllexport)
#else
#define AX_API __declspec(dllimport)
#endif
#else
#define AX_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ax_world ax_world;
enum ax_material { AX_ARGON, AX_WATER, AX_SILICON, AX_HYDROGEN };
enum ax_boundary { AX_WALLS, AX_PERIODIC };
enum ax_layout { AX_CLOUD, AX_CRYSTAL, AX_DROPS, AX_BULK, AX_EMPTY };
enum ax_tool { AX_HEAT, AX_COOL, AX_PUSH, AX_ATTRACT, AX_REPEL, AX_ERASE, AX_ADD };
enum ax_status { AX_OK, AX_INVALID, AX_FULL, AX_UNSTABLE, AX_BAD_SAVE, AX_ERROR, AX_IDLE };
enum { AX_MAX_COUNT = 16384, AX_MAX_H = 8, AX_MAX_H_PAIRS = 28, AX_ABI = 1 };
typedef struct ax_vec {
    double x, y, z;
} ax_vec;
typedef struct ax_config {
    uint32_t material, boundary, layout, count;
    uint64_t seed;
    double box, temperature, tau, step, mass; /* tau = 0 for isolated dynamics */
} ax_config;
typedef struct ax_properties {
    double mass, sigma, epsilon, lambda, cutoff, spacing, step, room, maximum;
} ax_properties;
typedef struct ax_body {
    ax_vec position, velocity, force;
    uint32_t id, neighbors, ordered, dense;
    double order; /* local q6 or q3 */
} ax_body;
typedef struct ax_hpair {
    uint32_t first, second, bound; /* stable IDs, short mutual singlet pair */
    double distance, singlet;      /* separation, singlet projector expectation */
} ax_hpair;
typedef struct ax_stats {
    uint64_t steps;
    uint32_t count, dense, ordered, largest, second, domains;
    double time, temperature, kinetic, potential, pressure_mpa, density_g_cm3;
    double order, coordination, heat, work;
    ax_vec momentum; /* u Angstrom/fs */
} ax_stats;
typedef struct ax_brush {
    uint32_t tool;
    ax_vec center, direction;
    double radius, amount; /* K for heat/cool, Angstrom/fs for impulse, 1..256 sites for add */
} ax_brush;
/* A homogeneous dilute gas, in seconds, cm, eV, K. Each proton ID is
 * 1..total. Its occupant is 0 for an ion or the bound electron ID. */
typedef struct ax_plasma {
    uint64_t random, emitted, absorbed;
    uint32_t total, atoms, occupant[AX_MAX_H];
    double time_s, radiated_eV, kinetic_draw_eV;
} ax_plasma;
typedef struct ax_radiation {
    double temperature, density_cm3, energy_eV, flux_cm2_s;
} ax_radiation;
typedef struct ax_rates {
    double alpha_cm3_s, sigma_cm2, captures_s, ionizations_s;
} ax_rates;
typedef struct ax_transition {
    uint32_t emission, proton, electron;
    double wait_s, kinetic_eV, photon_eV, wavelength_nm;
} ax_transition;
AX_API int ax_plasma_begin(ax_plasma *gas, uint32_t nuclei, uint64_t seed);
AX_API int ax_plasma_rates(const ax_plasma *gas, const ax_radiation *light, ax_rates *out);
/* Exact next-reaction clock for fixed conditions between events.
 * AX_IDLE means there is no possible event and the state is unchanged. */
AX_API int ax_plasma_event(ax_plasma *gas, const ax_radiation *light, ax_transition *out);
/* Introduce the neutral inventory into an externally cooled, confined
 * MD cell. Count, isotope and stable proton IDs are enforced. The cell
 * supplies new coordinates and velocities, with its own clock. */
AX_API ax_world *ax_confine(const ax_plasma *gas, const ax_config *cell);
AX_API uint32_t ax_version(void);
AX_API const char *ax_error(void);
AX_API int ax_properties_of(uint32_t material, ax_properties *out);
AX_API int ax_defaults(uint32_t material, uint32_t layout, uint32_t count, ax_config *out);
AX_API ax_world *ax_create(const ax_config *config);
AX_API void ax_destroy(ax_world *world);
AX_API int ax_configuration(const ax_world *world, ax_config *out);
AX_API int ax_reset(ax_world *world, const ax_config *config);
AX_API int ax_step(ax_world *world, uint32_t steps);
AX_API int ax_bath(ax_world *world, double temperature, double tau);
AX_API int ax_box(ax_world *world, double length, uint32_t boundary, int scale_positions);
AX_API int ax_apply(ax_world *world, const ax_brush *brush, uint32_t *affected);
/* Replace all sites. Only position and velocity are read. IDs start at 1. */
AX_API int ax_replace(ax_world *world, const ax_body *sites, uint32_t count);
/* Replace positions/velocities for existing stable IDs as one transaction.
 * Other particles, velocities, clock and thermostat state are retained.
 * The change in the bulk Hamiltonian is recorded as external work. */
AX_API int ax_update(ax_world *world, const ax_body *sites, uint32_t count);
AX_API int ax_observe(ax_world *world, ax_stats *out);
AX_API int ax_read(ax_world *world, ax_body *out, uint32_t capacity);
/* H spin model only. Set out=NULL and capacity=0 to query the count. */
AX_API int ax_pairs(const ax_world *world, ax_hpair *out, uint32_t capacity, uint32_t *count);
/* g(r) at equally spaced bin centres, normalized to the whole box. */
AX_API int ax_rdf(ax_world *world, double radius, double *out, uint32_t bins);
AX_API size_t ax_save_size(const ax_world *world);
AX_API int ax_save(const ax_world *world, void *out, size_t capacity);
AX_API int ax_restore(ax_world *world, const void *data, size_t size);
#ifdef __cplusplus
}
#endif
#endif
