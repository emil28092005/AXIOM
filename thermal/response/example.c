// An integration loop independent of Qt, Godot and Vulkan.
#include "axiom_response.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "axiom-response-example last.axt [new.axj]\n");
        return 2;
    }
    axrp_world *world = axrp_open(argv[1], 42, 2, 4);
    if (!world) {
        fprintf(stderr, "%s\n", axrp_error());
        return 1;
    }
    axrp_info info;
    int success = axrp_describe(world, &info) == 0;
    const axrp_vec velocity_change = {1000., 0., 0.};
    if (success)
        success = axrp_kick(world, 22, velocity_change) == 0;
    // A renderer may run this loop on a worker and draw the latest full frame.
    for (int tick = 0; success && tick < 60; tick++) {
        axrp_frame f;
        success = axrp_advance(world, 1) == 0 && axrp_read(world, -1, &f) == 0;
        if (success && f.time_fs % 10 == 0) {
            axrp_vec p = f.arm[0].position[21], q = f.arm[1].position[21];
            const double shift = hypot(hypot(p.x-q.x, p.y-q.y), p.z-q.z);
            printf("%u fs    %.6f A    %.6f meV    %u slices\n",
                   f.time_fs, shift, f.work_eV * 1000., info.beads);
        }
    }
    if (success && argc == 3)
        success = axrp_save(world, argv[2]) == 0;
    if (!success)
        fprintf(stderr, "%s\n", axrp_error());
    axrp_close(world);
    return success ? 0 : 1;
}
