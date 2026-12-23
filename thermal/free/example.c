// Standalone game loop. Link with libaxiom_vacuum and libm.
#include "axiom_vacuum.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "axiom-vacuum-example demo-cool.axu [new.axu]\n");
        return 2;
    }
    axvc_world *world = axvc_restore(argv[1]);
    if (!world) {
        fprintf(stderr, "%s\n", axvc_error());
        return 1;
    }
    axvc_frame f;
    if (axvc_trim(world, 10000, 1) || axvc_read(world, -1, &f))
        goto fail;
    unsigned marker = f.outer;
    axvc_vec p = f.position[marker - 1];
    double x = p.x - f.center.x, y = p.y - f.center.y, z = p.z - f.center.z;
    double scale = 1200 / sqrt(x * x + y * y + z * z);
    axvc_vec dv = {scale * x, scale * y, scale * z};
    if (axvc_kick(world, marker, dv))
        goto fail;
    for (int tick = 0; tick < 100; ++tick) {
        if (axvc_advance(world, AXVC_FRAME_FS) || axvc_read(world, -1, &f))
            goto fail;
        // Render f.position[0..95], in unwrapped coordinates.
        if (tick % 20 == 19)
            printf("%u fs    molecule %u    group %u    E/N %.6f K\n", f.time_fs, marker, f.largest,
                   (f.kinetic_K + f.localization_K + f.potential_K) / AXVC_N);
    }
    if (argc == 3 && axvc_save(world, argv[2]))
        goto fail;
    axvc_close(world);
    return 0;
fail:
    fprintf(stderr, "%s\n", axvc_error());
    axvc_close(world);
    return 1;
}
