/* A minimal game client with fixed ticks and a reproducible snapshot.
 * A renderer can interpolate each ID between two consecutive ax_read calls.
 */
#include <axiom.h>
#include <stdio.h>
#include <stdlib.h>

enum { COUNT = 216 };

static int simulate(ax_world *world) {
    ax_body draw[COUNT];
    ax_stats s;
    for (unsigned tick = 0; tick < 120; ++tick) {
        if (tick == 30 && ax_bath(world, 76., 640.) != AX_OK)
            return 0;
        if (tick == 60) {
            ax_brush push = {.tool = AX_PUSH, .direction = {1, 0, 0}, .radius = 10., .amount = .00035};
            uint32_t touched;
            if (ax_apply(world, &push, &touched) != AX_OK || !touched)
                return 0;
        }
        if (ax_step(world, 16) != AX_OK || ax_read(world, draw, COUNT) != AX_OK)
            return 0;
        if (tick % 20 == 19) {
            if (ax_observe(world, &s) != AX_OK || s.count != COUNT)
                return 0;
            printf("t=%5.0f fs   T=%6.2f K   ordered=%3u   x[%u]=%7.3f A\n", s.time, s.temperature, s.ordered,
                   draw[0].id, draw[0].position.x);
        }
    }
    return 1;
}

int main(void) {
    ax_config config;
    if (ax_version() != AX_ABI || ax_defaults(AX_ARGON, AX_CRYSTAL, COUNT, &config) != AX_OK)
        return EXIT_FAILURE;
    config.temperature = 24.;
    ax_world *world = ax_create(&config);
    if (!world || !simulate(world)) {
        fprintf(stderr, "AXIOM: %s\n", ax_error());
        ax_destroy(world);
        return EXIT_FAILURE;
    }
    ax_destroy(world);
    return EXIT_SUCCESS;
}
