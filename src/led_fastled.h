#ifndef LED_FASTLED_H
#define LED_FASTLED_H

#include "led_animation.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Render through FastLED's color functions into the existing RGB frame. */
void led_fastled_render(led_mode_t mode, uint32_t elapsed_ms, led_rgb_t color,
                        uint8_t level, led_rgb_t pixels[LED_COUNT]);

#ifdef __cplusplus
}
#endif

#endif
