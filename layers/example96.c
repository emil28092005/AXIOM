/* Example game loop. Advance one 10 fs interval per update.
 * Compile with the command in LAYERS.md. The simulator owns no graphics.
 */
#include "axiom96.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage   %s sample/layers/mix 90\n", argv[0]);
        return 2;
    }
    ax96_world *w = ax96_open(argv[1], 42);
    ax96_origin src;
    ax96_frame state;
    if (!w || ax96_info(w, &src) || ax96_push(w, 2, atoi(argv[2]), 3))
        goto problem;
    printf("H2 #1   nuclei %u, %u   electrons %u, %u\n", src.proton[0], src.proton[1], src.electron[0],
           src.electron[1]);
    do {
        if (ax96_steps(w, 1) || ax96_read(w, -1, &state))
            goto problem;
        /* Pass state.position[] and state.velocity[] to the renderer. */
        if (state.time_fs % 200 == 0)
            printf("%4u fs   %s   HCP %2u   FCC %2u   T %5.2f K   W %.6f eV\n", state.time_fs,
                   state.sequence, state.hcp, state.fcc, state.temperature_K, state.work_eV);
    } while (ax96_remaining(w));
    ax96_close(w);
    return 0;
problem:
    fprintf(stderr, "%s\n", ax96_error());
    ax96_close(w);
    return 1;
}
