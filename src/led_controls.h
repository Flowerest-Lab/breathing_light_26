#ifndef LED_CONTROLS_H
#define LED_CONTROLS_H

#include <stdbool.h>
#include <stdint.h>

#include "led_animation.h"

enum {
    BUTTON_COUNT = 3,
    BUTTON_DEBOUNCE_MS = 30,
    BUTTON_SW1_MASK = 1U << 0,
    BUTTON_SW2_MASK = 1U << 1,
    BUTTON_SW3_MASK = 1U << 2,
};

typedef struct {
    bool candidate_down;
    bool stable_down;
    uint32_t changed_at_ms;
} led_button_t;

typedef struct {
    led_button_t buttons[BUTTON_COUNT];
    led_mode_t mode;
    uint32_t mode_started_ms;
} led_controls_t;

void led_controls_init(led_controls_t *controls, uint32_t now_ms, uint8_t down_mask);
/* A fresh debounced press selects and restarts its mode; release keeps playing. */
bool led_controls_update(led_controls_t *controls, uint32_t now_ms, uint8_t down_mask);

#endif
