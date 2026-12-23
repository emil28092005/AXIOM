#include "axiom_triad.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: axiom-triad-example cc-pvtz.bin\n");
        return 2;
    }
    static axtr_surface surface;
    FILE *f = fopen(argv[1], "rb");
    if (!f)
        return 2;
    int ok = fread(surface, sizeof surface, 1, f) == 1 && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok || !axtr_valid(surface))
        return 2;

    const double m = 1.00782503223;
    const double amu = 103.64269652680505;
    const double v = sqrt(2.0 * 1.8 / (m * amu));
    /* Right H arrives 0.50 fs later in free flight. Record every 0.1 fs. */
    axtr_state state = {m, m, m, -7, 0, 7 + 0.50 * v, v, 0, -v, 0.005, 20};
    static axtr_state frames[1000];
    if (axtr_run(surface, state, 1000, frames))
        return 3;
    double max_error = 0.;
    for (size_t i = 0; i < 1000; ++i) {
        const double *s = frames[i];
        max_error = fmax(max_error, fabs(s[AXTR_K] + s[AXTR_V] - 3.60));
    }
    double dv = state[6] - state[7];
    double energy = 0.25 * m * amu * dv * dv + state[AXTR_V12];
    double separation = state[5] - 0.5 * (state[3] + state[4]);
    double velocity = state[8] - 0.5 * (state[6] + state[7]);
    if (!(energy < 0 && separation > 9.75 && velocity > 0 && max_error < 1.e-6))
        return 4;
    printf("100 fs   12 bound   Eint %.8f eV   gap %.6f A   max |dE| %.3g eV\n", energy,
           separation, max_error);
    return 0;
}
