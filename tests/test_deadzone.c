/* Stick deadzone (remap.c: deadzone_apply). */
#include "remap.h"

#include <stdio.h>
#include <stdlib.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void dz(int x, int y, int pct, int *ox, int *oy)
{
    uint8_t a = (uint8_t)x, b = (uint8_t)y;
    deadzone_apply(&a, &b, pct);
    *ox = a; *oy = b;
}

int main(void)
{
    int x, y;

    /* Off: untouched. */
    dz(200, 30, 0, &x, &y);
    CHECK(x == 200 && y == 30, "off changed %d,%d", x, y);

    /* The drift measured on a worn Xbox stick (~83% up) reads centered at 87%. */
    dz(128 + 7, 128 - 105, 87, &x, &y);
    CHECK(x == 128 && y == 128, "drift not removed: %d,%d", x, y);

    /* Fully pushed still reaches the end in each direction. */
    dz(255, 128, 87, &x, &y);  CHECK(x == 255 && y == 128, "right %d,%d", x, y);
    dz(0, 128, 87, &x, &y);    CHECK(x <= 1 && y == 128, "left %d,%d", x, y);
    dz(128, 0, 87, &x, &y);    CHECK(x == 128 && y <= 1, "up %d,%d", x, y);
    dz(128, 255, 87, &x, &y);  CHECK(x == 128 && y == 255, "down %d,%d", x, y);

    /* Just past the edge: a small output, same direction. */
    dz(128 + 117, 128, 87, &x, &y);   /* 92% -> (0.92-0.87)/0.13 = 38% */
    CHECK(x > 128 + 40 && x < 128 + 56 && y == 128, "ramp %d,%d", x, y);

    /* Diagonal keeps its angle. */
    dz(128 + 100, 128 + 100, 87, &x, &y);
    CHECK(x == y && x > 128, "diagonal %d,%d", x, y);

    /* Center stays center at any setting. */
    dz(128, 128, 99, &x, &y);  CHECK(x == 128 && y == 128, "center %d,%d", x, y);

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("deadzone: all checks passed\n");
    return 0;
}
