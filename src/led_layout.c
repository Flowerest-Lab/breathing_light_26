#include "led_layout.h"

#define ARRAY_COUNT(values) (sizeof(values) / sizeof((values)[0]))

/* Each shape keeps the supplied order, starting at its top-center LED. */
static const uint8_t inner_triangle[] = {
    37, 36, 35,
    31, 30, 29, 28, 27,
    47, 46, 45, 44, 43,
    39, 38,
};

static const uint8_t inner_circle[] = {
    15, 16, 34, 33, 32,
    21, 22, 23, 24, 25, 26,
    49, 48, 5, 6, 7, 8, 9,
    42, 41, 40, 14,
};

static const uint8_t outer_triangle[] = {
    17, 18, 66, 65, 64, 19, 20,
    50, 51, 52, 2, 3, 4,
    10, 11, 80, 78, 12, 13,
};

static const uint8_t outer_circle[] = {
    72, 71, 70, 69, 68, 67, 65,
    63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53,
    1, 91, 90, 89, 88, 87, 86, 85, 84, 83, 82, 81,
    79, 77, 76, 75, 74, 73,
};

/* LED65 intentionally belongs to both the outer triangle and outer circle. */
const led_ring_t led_rings[LED_RING_COUNT] = {
    {inner_triangle, ARRAY_COUNT(inner_triangle)},
    {inner_circle, ARRAY_COUNT(inner_circle)},
    {outer_triangle, ARRAY_COUNT(outer_triangle)},
    {outer_circle, ARRAY_COUNT(outer_circle)},
};

_Static_assert(ARRAY_COUNT(inner_triangle) == 15, "Inner triangle layout changed");
_Static_assert(ARRAY_COUNT(inner_circle) == 22, "Inner circle layout changed");
_Static_assert(ARRAY_COUNT(outer_triangle) == 19, "Outer triangle layout changed");
_Static_assert(ARRAY_COUNT(outer_circle) == 36, "Outer circle layout changed");
