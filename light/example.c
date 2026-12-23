/* Two opposed photon pairs in vacuum. Choose equal velocities for p and
   e- by scaling the photon energies by the particle rest masses. This
   example verifies only the channel kinematics, without a spatial model. */
#include "axiom_light.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int make(int code, double mass, double row[AXLI_SIZE]) {
    const double gamma = 1.18;
    row[0] = code;
    row[1] = row[2] = row[5] = gamma * mass;
    row[6] = -row[1];
    row[11] = 1.;
    return axli_run(row);
}

int main(void) {
    double proton[AXLI_SIZE] = {0}, electron[AXLI_SIZE] = {0};
    if (make(AXLI_PAIR_P, 938272089.43, proton) ||
        make(AXLI_PAIR_E, 510998.95069, electron)) return 1;
    for (int j = 0; j < 2; j++) {
        int at = 12 + 4 * j;
        double capture[AXLI_SIZE] = {AXLI_CAPTURE};
        memcpy(capture + 1, proton + at, 4 * sizeof(double));
        memcpy(capture + 5, electron + at, 4 * sizeof(double));
        capture[9] = j ? -1. : 1.;
        if (axli_run(capture)) return 2;
        for (int k = 0; k < 4; k++) {
            if (fabs(capture[1+k] + capture[5+k] - capture[12+k] - capture[16+k]) > 1.e-6)
                return 3;
        }
        double k = capture[22];
        if (fabs(k - 13.598434599702 / 1.18) > 1.e-6) return 4;
        printf("%s formed %s and emitted %.9f eV in the lab frame\n",
               j ? "pbar and e+" : "p and e-", j ? "Hbar" : "H", k);
    }
    double sub[AXLI_SIZE] = {AXLI_PAIR_E, 100000., 100000., 0., 0.,
                             100000., -100000., 0., 0., 0., 0., 1.};
    return axli_run(sub) == 2 ? 0 : 5;
}
