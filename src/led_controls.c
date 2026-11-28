#include "led_controls.h"

void led_controls_init(led_controls_t *controls, uint32_t now_ms, uint8_t down_mask)
{
    *controls = (led_controls_t) {
        .mode = LED_MODE_IDLE,
        .mode_started_ms = now_ms,
    };
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
        const bool down = (down_mask & (1U << i)) != 0;
        controls->buttons[i] = (led_button_t) {down, down, now_ms};
    }
}

bool led_controls_update(led_controls_t *controls, uint32_t now_ms, uint8_t down_mask)
{
    uint8_t pressed = 0;
    for (unsigned i = 0; i < BUTTON_COUNT; ++i) {
        led_button_t *button = &controls->buttons[i];
        const bool down = (down_mask & (1U << i)) != 0;
        if (down != button->candidate_down) {
            button->candidate_down = down;
            button->changed_at_ms = now_ms;
        }
        if (button->stable_down != button->candidate_down &&
            (uint32_t)(now_ms - button->changed_at_ms) >= BUTTON_DEBOUNCE_MS) {
            button->stable_down = button->candidate_down;
            if (button->stable_down) {
                pressed |= (uint8_t)(1U << i);
            }
        }
    }

    if (pressed & BUTTON_SW1_MASK) {
        controls->mode = LED_MODE_RIPPLE;
    } else if (pressed & BUTTON_SW2_MASK) {
        controls->mode = LED_MODE_REACTOR;
    } else if (pressed & BUTTON_SW3_MASK) {
        controls->mode = LED_MODE_EARTH;
    } else {
        return false;
    }
    controls->mode_started_ms = now_ms;
    return true;
}
