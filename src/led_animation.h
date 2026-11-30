#ifndef LED_ANIMATION_H
#define LED_ANIMATION_H

#include <stdint.h>

#include "led_layout.h"

enum {
    BASE_RED_LEVEL = 1,
    WAVE_WHITE_LEVEL = 1,
    WHITE_RING_MS = 350,
    RED_PAUSE_MS = 600,
    FRAME_INTERVAL_MS = 25,
    WEB_MAX_LEVEL = 64,
    REACTOR_ROTATION_MS = 7200,
    REACTOR_BREATH_MS = 6000,
    REACTOR_RISE_MS = 2400,
    REACTOR_MIN_GAIN_Q8 = 160, /* 62.5% of the low-brightness peak. */
    REACTOR_MAX_LEVEL = 8,
    EARTH_ROTATION_MS = 18000,
    EARTH_MAX_LEVEL = 64,
};

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} led_rgb_t;

typedef enum {
    LED_MODE_IDLE = 0,
    LED_MODE_RIPPLE,
    LED_MODE_REACTOR,
    LED_MODE_EARTH,
    LED_MODE_SOLID,
    LED_MODE_BREATHE,
    LED_MODE_ORBIT,
    LED_MODE_RAINBOW,
    LED_MODE_TRAIL,
    LED_MODE_OCEAN,
    LED_MODE_LAVA,
} led_mode_t;

/* Steps 0..3 highlight one ring. Any other step restores the red background. */
#ifdef __cplusplus
extern "C" {
#endif
void led_animation_render(unsigned step, led_rgb_t pixels[LED_COUNT]);

void led_animation_render_mode(led_mode_t mode, uint32_t elapsed_ms,
                               led_rgb_t pixels[LED_COUNT]);

void led_animation_render_controlled(led_mode_t mode, uint32_t elapsed_ms,
                                     led_rgb_t color, uint8_t brightness,
                                     led_rgb_t pixels[LED_COUNT]);

#ifdef __cplusplus
}
#endif
#endif
