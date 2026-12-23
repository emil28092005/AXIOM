/* Compile as plain C and link only the public SDK. */
#include "axiom.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(e)                                                                                             \
    do {                                                                                                     \
        if (!(e)) {                                                                                          \
            fprintf(stderr, "%s:%d %s %s\n", __FILE__, __LINE__, #e, ax_error());                            \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
int main(void) {
    ax_config config;
    CHECK(ax_version() == AX_ABI && ax_create(NULL) == NULL && *ax_error());
    CHECK(AX_INVALID == ax_defaults(55, AX_EMPTY, 0, &config));
    CHECK(AX_INVALID == ax_defaults(AX_ARGON, AX_BULK, 300, &config));
    CHECK(AX_OK == ax_defaults(AX_ARGON, AX_BULK, 256, &config));
    CHECK(AX_INVALID == ax_defaults(AX_WATER, AX_BULK, 65, &config));
    CHECK(AX_OK == ax_defaults(AX_WATER, AX_BULK, 64, &config));
    CHECK(AX_INVALID == ax_defaults(AX_SILICON, AX_DROPS, 1, &config));
    CHECK(AX_OK == ax_defaults(AX_ARGON, AX_EMPTY, 200, &config));
    ax_world *w = ax_create(&config);
    CHECK(w);
    CHECK(AX_INVALID == ax_bath(w, NAN, 120));
    CHECK(AX_OK == ax_step(w, 30));
    ax_brush brush = {AX_ADD, {0, 0, 0}, {0, 0, 0}, 14, 40};
    uint32_t n = 0;
    CHECK(AX_OK == ax_apply(w, &brush, &n) && n == 40);
    ax_stats s;
    CHECK(AX_OK == ax_observe(w, &s) && s.count == 40);
    CHECK(AX_OK == ax_bath(w, 85, 200) && AX_OK == ax_step(w, 300));
    ax_body p[40];
    CHECK(AX_FULL == ax_read(w, p, 5));
    CHECK(AX_OK == ax_read(w, p, 40));
    CHECK(AX_INVALID == ax_replace(w, NULL, 3));
    p[0].position = p[1].position;
    CHECK(AX_UNSTABLE == ax_replace(w, p, 40));
    CHECK(AX_OK == ax_observe(w, &s) && s.steps == 330);
    size_t bytes = ax_save_size(w);
    unsigned char *data = malloc(bytes), *check = malloc(bytes);
    CHECK(data && check);
    CHECK(AX_FULL == ax_save(w, data, bytes - 1));
    CHECK(AX_OK == ax_save(w, data, bytes));
    CHECK(AX_BAD_SAVE == ax_restore(w, data, bytes - 4));
    data[60] ^= 1;
    CHECK(AX_BAD_SAVE == ax_restore(w, data, bytes));
    data[60] ^= 1;
    CHECK(AX_OK == ax_save(w, check, bytes) && memcmp(data, check, bytes) == 0);
    for (int i = AX_HEAT; i <= AX_REPEL; i++) {
        ax_brush b = {(uint32_t)i, {0, 0, 0}, {0, 1, 0}, config.box, i <= AX_COOL ? 15. : .0009};
        CHECK(AX_OK == ax_apply(w, &b, &n) && n == 40);
        CHECK(AX_OK == ax_step(w, 10));
    }
    double hist[64] = {0};
    CHECK(AX_OK == ax_rdf(w, config.box / 2, hist, 64));
    double sum = 0;
    for (int i = 0; i < 64; i++) {
        CHECK(hist[i] >= 0);
        sum += hist[i];
    }
    CHECK(sum > 0);
    brush.radius = config.box;
    brush.tool = AX_ERASE;
    CHECK(AX_OK == ax_apply(w, &brush, &n) && n == 40);
    CHECK(AX_OK == ax_observe(w, &s) && !s.count);
    CHECK(AX_OK == ax_restore(w, data, bytes) && AX_OK == ax_save(w, check, bytes) &&
          memcmp(data, check, bytes) == 0);
    free(data);
    free(check);
    ax_destroy(w);
    return 0;
}
