#ifndef LED_WEB_H
#define LED_WEB_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "led_animation.h"

typedef struct {
    bool power;
    bool button_preset;
    led_mode_t mode;
    uint8_t brightness;
    led_rgb_t color;
    uint32_t started_ms;
    uint32_t revision;
} led_web_state_t;

esp_err_t led_web_start(void);
led_web_state_t led_web_read_state(void);
void led_web_select_button(led_mode_t mode);

#endif
