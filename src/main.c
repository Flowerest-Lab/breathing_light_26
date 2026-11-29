#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "led_animation.h"
#include "led_controls.h"
#include "led_web.h"

enum {
    LED_DATA_PIN = 10,
    SW1_PIN = 5,
    SW2_PIN = 6,
    SW3_PIN = 7,
    RMT_CLOCK_HZ = 20000000,
    TICKS_PER_BIT = 25,
    RESET_HALF_TICKS = 3000,
};

static rmt_channel_handle_t channel;
static rmt_encoder_handle_t encoder;
static rmt_symbol_word_t frame[LED_COUNT * 24 + 1];
static led_rgb_t pixels[LED_COUNT];
static led_controls_t controls;
static uint32_t last_frame_ms;
static uint32_t last_revision;

/* C entry points compatible with the installed Arduino runtime. */
void setup(void) __asm__("_Z5setupv");
void loop(void) __asm__("_Z4loopv");

static void encode_channel(rmt_symbol_word_t **next, uint8_t value)
{
    for (int bit = 7; bit >= 0; --bit) {
        const unsigned high_ticks = (value & (1U << bit)) ? 15 : 5;
        *(*next)++ = (rmt_symbol_word_t) {
            .level0 = 1,
            .duration0 = high_ticks,
            .level1 = 0,
            .duration1 = TICKS_PER_BIT - high_ticks,
        };
    }
}

static void send_frame(void)
{
    rmt_symbol_word_t *next = frame;
    for (size_t i = 0; i < LED_COUNT; ++i) {
        encode_channel(&next, pixels[i].green);
        encode_channel(&next, pixels[i].red);
        encode_channel(&next, pixels[i].blue);
    }

    /* Keep the line low for 300 us to latch all 91 pixels together. */
    *next++ = (rmt_symbol_word_t) {
        .duration0 = RESET_HALF_TICKS,
        .duration1 = RESET_HALF_TICKS,
    };
    const rmt_transmit_config_t config = {
        .flags.eot_level = 0,
    };
    ESP_ERROR_CHECK(rmt_transmit(channel, encoder, frame,
                                (size_t)(next - frame) * sizeof(*frame), &config));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(channel, 100));
}

static uint32_t milliseconds(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static uint8_t read_buttons(void)
{
    uint8_t down = 0;
    if (gpio_get_level(SW1_PIN) == 0) {
        down |= BUTTON_SW1_MASK;
    }
    if (gpio_get_level(SW2_PIN) == 0) {
        down |= BUTTON_SW2_MASK;
    }
    if (gpio_get_level(SW3_PIN) == 0) {
        down |= BUTTON_SW3_MASK;
    }
    return down;
}

void setup(void)
{
    const gpio_config_t button_config = {
        .pin_bit_mask = (1ULL << SW1_PIN) | (1ULL << SW2_PIN) | (1ULL << SW3_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button_config));

    const rmt_tx_channel_config_t tx_config = {
        .gpio_num = LED_DATA_PIN,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_CLOCK_HZ,
        .mem_block_symbols = 96,
        .trans_queue_depth = 1,
        .intr_priority = 3,
    };
    const rmt_copy_encoder_config_t encoder_config = {};

    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_config, &channel));
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&encoder_config, &encoder));
    ESP_ERROR_CHECK(rmt_enable(channel));

    vTaskDelay(pdMS_TO_TICKS(300));
    send_frame(); /* Clear any colors retained from the previous program. */
    const uint32_t now_ms = milliseconds();
    led_controls_init(&controls, now_ms, read_buttons());
    led_animation_render_mode(LED_MODE_IDLE, 0, pixels);
    send_frame();
    last_frame_ms = now_ms;

    const esp_err_t web_error = led_web_start();
    if (web_error != ESP_OK) {
        ESP_LOGE("lamp", "Web startup failed: %s", esp_err_to_name(web_error));
    }
}


void loop(void)
{
    const uint32_t button_now = milliseconds();
    if (led_controls_update(&controls, button_now, read_buttons())) {
        led_web_select_button(controls.mode);
    }

    const led_web_state_t state = led_web_read_state();
    const uint32_t now_ms = milliseconds();
    const bool animated = state.mode != LED_MODE_IDLE && state.mode != LED_MODE_SOLID;
    if (state.revision != last_revision ||
        (state.power && animated && now_ms - last_frame_ms >= FRAME_INTERVAL_MS)) {
        if (state.power && state.button_preset) {
            led_animation_render_mode(state.mode, now_ms - state.started_ms, pixels);
        } else if (state.power) {
            led_animation_render_controlled(state.mode, now_ms - state.started_ms,
                                             state.color, state.brightness, pixels);
        } else {
            memset(pixels, 0, sizeof(pixels));
        }
        send_frame();
        last_frame_ms = now_ms;
        last_revision = state.revision;
    }

    const TickType_t sleep_ticks = pdMS_TO_TICKS(5);
    vTaskDelay(sleep_ticks > 0 ? sleep_ticks : 1);
}
