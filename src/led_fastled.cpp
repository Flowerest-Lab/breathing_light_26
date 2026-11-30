#include <FastLED.h>

#include "led_fastled.h"

extern "C" void led_fastled_render(led_mode_t mode, uint32_t elapsed_ms,
                                   led_rgb_t color, uint8_t level,
                                   led_rgb_t pixels[LED_COUNT])
{
    CRGB ring_pixels[LED_COUNT];
    const uint8_t hue = rgb2hsv_approximate(CRGB(color.red, color.green, color.blue)).hue;
    const CRGBPalette16 palette = mode == LED_MODE_LAVA
        ? CRGBPalette16(LavaColors_p) : CRGBPalette16(OceanColors_p);

    for (unsigned r = 0; r < LED_RING_COUNT; ++r) {
        const led_ring_t &ring = led_rings[r];
        if (mode == LED_MODE_RAINBOW) {
            fill_rainbow(ring_pixels, ring.count, static_cast<uint8_t>(elapsed_ms / 20U), 7);
        } else if (mode == LED_MODE_OCEAN || mode == LED_MODE_LAVA) {
            const uint8_t color_step = mode == LED_MODE_LAVA
                ? static_cast<uint8_t>(256U / ring.count) : 1;
            fill_palette(ring_pixels, ring.count, static_cast<uint8_t>(elapsed_ms / 50U),
                         color_step, palette, 255, LINEARBLEND);
        } else {
            fill_solid(ring_pixels, ring.count, CRGB::Black);
            if (mode == LED_MODE_TRAIL) {
                const uint32_t step = elapsed_ms / 50U;
                // Rebuild the tail so skipped frames, restarts and color edits are deterministic.
                // After 255 fades each 8-bit channel is zero, so earlier history cannot contribute.
                const uint32_t first = step > 255U ? step - 255U : 0;
                for (uint32_t frame = first; frame <= step; ++frame) {
                    fadeToBlackBy(ring_pixels, ring.count, 35);
                    ring_pixels[frame % ring.count] = CHSV(hue, 255, 255);
                }
            }
        }

        for (size_t i = 0; i < ring.count; ++i) {
            // Brightness is applied after FastLED produces the full-resolution effect.
            CRGB output = ring_pixels[i];
            output.nscale8_video(level);
            pixels[ring.numbers[i] - 1U] = {output.r, output.g, output.b};
        }
    }
}
