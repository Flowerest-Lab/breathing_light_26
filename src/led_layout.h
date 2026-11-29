#ifndef LED_LAYOUT_H
#define LED_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

enum {
    LED_COUNT = 91,
    LED_RING_COUNT = 4,
};

typedef struct {
    const uint8_t *numbers; /* Physical LED numbers, starting at 1. */
    size_t count;
} led_ring_t;

/* Innermost triangle, inner circle, outer triangle, outer circle. */
#ifdef __cplusplus
extern "C" {
#endif
extern const led_ring_t led_rings[LED_RING_COUNT];
#ifdef __cplusplus
}
#endif

#endif
