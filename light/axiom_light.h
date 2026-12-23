#ifndef AXIOM_LIGHT_H
#define AXIOM_LIGHT_H
#ifdef __cplusplus
extern "C" {
#endif

enum { AXLI_PAIR_E = 1, AXLI_PAIR_P = 2, AXLI_CAPTURE = 3, AXLI_SIZE = 24 };

/* Energies in eV. Four-vectors are (E, c px, c py, c pz).
   row[0]     operation
   row[1..4], [5..8]  the two input four-vectors
   row[9..11] unit direction in the specified frame
   row[12..15], [16..19]  two output four-vectors
   row[20]    total energy in the centre of momentum

   Pair production. Input two photons and the CM direction of the e- or p.
   A rotation-free boost aligns CM axes with laboratory axes.
   Outputs are e-,e+ or p,pbar. row[21] is beta in CM, [22] is cos(theta*)
   relative to photon 1 there. For electrons [23] gives d sigma/d cos(theta*)
   in m^2. No point-particle cross section is applied to the proton.
   Capture. Input p,e- or pbar,e+ and the photon direction in the lab.
   Output H(1s),photon or Hbar(1s),photon. [21] is relative kinetic energy,
   [22] the emitted photon energy in the lab, [23] zero.
   No probability of a meeting or a capture is implied by a kinematic result.

   Return 0 on success. 1 for null, 2 for invalid or unsupported input
   (e.g. below threshold). The input remains unchanged on failure. */
int axli_run(double row[AXLI_SIZE]);

#ifdef __cplusplus
}
#endif
#endif
