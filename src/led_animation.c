#include "led_animation.h"

#include <math.h>
#include <stdbool.h>

#include "led_earth_data.h"

static void paint_ring(unsigned ring_index, led_rgb_t color,
                       led_rgb_t pixels[LED_COUNT])
{
    const led_ring_t *ring = &led_rings[ring_index];
    for (size_t i = 0; i < ring->count; ++i) {
        const size_t index = (size_t)ring->numbers[i] - 1U;
        if (index < LED_COUNT) {
            pixels[index] = color;
        }
    }
}

void led_animation_render(unsigned step, led_rgb_t pixels[LED_COUNT])
{
    for (size_t i = 0; i < LED_COUNT; ++i) {
        pixels[i] = (led_rgb_t) {
            .red = BASE_RED_LEVEL,
            .green = 0,
            .blue = 0,
        };
    }

    if (step >= LED_RING_COUNT) {
        return;
    }

    paint_ring(step, (led_rgb_t) {
        .red = WAVE_WHITE_LEVEL,
        .green = WAVE_WHITE_LEVEL,
        .blue = WAVE_WHITE_LEVEL,
    }, pixels);
}

/* Smoothstep on a 0..255 scale, using integer arithmetic only. */
static uint8_t ease(uint32_t value)
{
    return (uint8_t)((value * value * (765U - 2U * value) + 32512U) / 65025U);
}

/* Keep fractional channel levels until the final per-pixel conversion. */
typedef struct {
    uint16_t red;
    uint16_t green;
    uint16_t blue;
} led_rgb_q8_t;

static uint16_t mix_channel(uint16_t base, uint16_t peak, uint8_t weight)
{
    return (uint16_t)(((uint32_t)base * (255U - weight)
                      + (uint32_t)peak * weight + 127U) / 255U);
}

static led_rgb_q8_t mix_color(led_rgb_q8_t base,
                             led_rgb_q8_t peak, uint8_t weight)
{
    return (led_rgb_q8_t) {
        mix_channel(base.red, peak.red, weight),
        mix_channel(base.green, peak.green, weight),
        mix_channel(base.blue, peak.blue, weight),
    };
}

static uint8_t arc_weight(uint32_t position, uint32_t head, uint32_t length,
                          uint32_t radius)
{
    uint32_t distance = position > head ? position - head : head - position;
    if (distance > length / 2U) {
        distance = length - distance;
    }
    if (distance >= radius) {
        return 0;
    }
    return ease((radius - distance) * 255U / radius);
}

static uint32_t multiply_gain(uint32_t a, uint32_t b)
{
    return (uint32_t)(((uint64_t)a * b + 32768U) >> 16);
}

static uint32_t breath_gain_q16(uint32_t elapsed_ms, uint32_t period,
                                uint32_t rise, uint32_t minimum)
{
    const uint32_t phase = elapsed_ms % period;
    const uint32_t x = phase <= rise
        ? phase * 1024U / rise
        : (period - phase) * 1024U /
          (period - rise);

    /* 6t^5 - 15t^4 + 10t^3; both slope and curvature vanish at the ends.
       x is Q10, the numerator is Q50, and the eased result is Q16. */
    const uint32_t curve = 10U * 1024U * 1024U + 6U * x * x
                            - 15U * 1024U * x;
    const uint64_t numerator = (uint64_t)x * x * x * curve;
    const uint32_t eased = (uint32_t)((numerator + (1ULL << 33)) >> 34);
    return minimum + (uint32_t)(((uint64_t)(65536U - minimum) * eased
                                 + 32768U) >> 16);
}

static uint8_t scaled_channel(uint16_t value_q8, uint32_t gain_q16,
                              size_t pixel_index)
{
    const uint32_t scaled_q8 = ((uint32_t)value_q8 * gain_q16 + 32768U) >> 16;
    /* Fixed spatial thresholds spread low-level rounding across the LEDs.
       All three channels share one threshold, so the white core stays neutral.
       No time-varying dither is used at the 40 Hz animation refresh rate. */
    const uint32_t rounding = ((uint32_t)pixel_index * 73U + 37U) & 255U;
    return (uint8_t)((scaled_q8 + rounding) >> 8);
}

static void paint_pixel(size_t index, led_rgb_q8_t color, uint32_t gain_q16,
                        led_rgb_t pixels[LED_COUNT])
{
    if (index < LED_COUNT) {
        pixels[index] = (led_rgb_t) {
            scaled_channel(color.red, gain_q16, index),
            scaled_channel(color.green, gain_q16, index),
            scaled_channel(color.blue, gain_q16, index),
        };
    }
}

static void paint_ring_scaled(unsigned ring_index, led_rgb_q8_t color,
                                uint32_t gain_q16, led_rgb_t pixels[LED_COUNT])
{
    const led_ring_t *ring = &led_rings[ring_index];
    for (size_t i = 0; i < ring->count; ++i) {
        paint_pixel((size_t)ring->numbers[i] - 1U, color, gain_q16, pixels);
    }
}

_Static_assert(REACTOR_RISE_MS > 0 && REACTOR_RISE_MS < REACTOR_BREATH_MS,
               "The reactor needs both a rise and a fall interval");
_Static_assert(REACTOR_MIN_GAIN_Q8 > 0 && REACTOR_MIN_GAIN_Q8 <= 256,
               "The reactor brightness floor must be in (0, 1]");

static void render_reactor(uint32_t elapsed_ms, led_rgb_t pixels[LED_COUNT])
{
    for (size_t i = 0; i < LED_COUNT; ++i) {
        pixels[i] = (led_rgb_t) {0, 0, 0};
    }

    /* Red armor outline, cool metal circle, neutral white core.
       One shared envelope makes every layer breathe together. */
    const uint32_t gain_q16 = breath_gain_q16(elapsed_ms, REACTOR_BREATH_MS,
                                            REACTOR_RISE_MS, REACTOR_MIN_GAIN_Q8 * 256U);
    paint_ring_scaled(2, (led_rgb_q8_t) {6U * 256U, 0, 0},
                       gain_q16, pixels);
    paint_ring_scaled(1, (led_rgb_q8_t) {3U * 256U, 4U * 256U, 5U * 256U},
                       gain_q16, pixels);
    const uint16_t core = REACTOR_MAX_LEVEL * 256U;
    paint_ring_scaled(0, (led_rgb_q8_t) {core, core, core}, gain_q16, pixels);

    /* Two broad opposite arcs rotate in the supplied outer-circle order. */
    const led_ring_t *outer = &led_rings[3];
    const uint32_t length = (uint32_t)outer->count * 256U;
    const uint32_t gold_head = (elapsed_ms % REACTOR_ROTATION_MS)
                               * length / REACTOR_ROTATION_MS;
    const uint32_t silver_head = (gold_head + length / 2U) % length;
    for (size_t i = 0; i < outer->count; ++i) {
        const uint32_t position = (uint32_t)i * 256U;
        led_rgb_q8_t color = {2U * 256U, 2U * 256U, 2U * 256U};
        color = mix_color(color, (led_rgb_q8_t) {
                              REACTOR_MAX_LEVEL * 256U, 5U * 256U, 256U},
                          arc_weight(position, gold_head, length, 7U * 256U));
        color = mix_color(color, (led_rgb_q8_t) {5U * 256U, 6U * 256U, 7U * 256U},
                          arc_weight(position, silver_head, length, 7U * 256U));
        const size_t index = (size_t)outer->numbers[i] - 1U;
        /* Outer-circle motion owns shared LED65 in this mode. */
        paint_pixel(index, color, gain_q16, pixels);
    }
}

_Static_assert(sizeof(earth_led_xy) / sizeof(earth_led_xy[0]) == LED_COUNT,
               "Each LED needs a globe sample");
_Static_assert(sizeof(earth_fill_drive) == LED_COUNT,
               "Each LED needs a diffusion gain");

static float land_cell(unsigned column, unsigned row)
{
    const uint8_t pair = earth_land[row][column / 2U];
    return (column & 1U) ? pair & 15U : pair >> 4U;
}

static uint8_t land_weight(float longitude, float latitude)
{
    /* The renderer supplies longitude in [-450, 110]. Wrap across the date line. */
    float x = (longitude + 540.0f) / 5.0f - 0.5f;
    if (x >= EARTH_MAP_WIDTH) {
        x -= EARTH_MAP_WIDTH;
    }
    const float y = fmaxf(0.0f, fminf(EARTH_MAP_HEIGHT - 1.0f,
                                     (90.0f - latitude) / 5.0f - 0.5f));
    const unsigned left = (unsigned)x;
    const unsigned top = (unsigned)y;
    const unsigned right = (left + 1U) % EARTH_MAP_WIDTH;
    const unsigned bottom = top + (top + 1U < EARTH_MAP_HEIGHT);
    const float east = x - left;
    const float south = y - top;
    const float north_land = land_cell(left, top) * (1.0f - east)
                             + land_cell(right, top) * east;
    const float south_land = land_cell(left, bottom) * (1.0f - east)
                             + land_cell(right, bottom) * east;
    return (uint8_t)(17.0f * (north_land * (1.0f - south) + south_land * south) + 0.5f);
}

static void render_earth(uint32_t elapsed_ms, uint32_t brightness_gain,
                         led_rgb_t pixels[LED_COUNT])
{
    /* Place Africa near the center at startup, then rotate only the surface. */
    const float meridian = 18.0f - (elapsed_ms % EARTH_ROTATION_MS)
                                   * (360.0f / EARTH_ROTATION_MS);
    const float degrees = 57.2957795f;
    const led_rgb_q8_t ocean = {0, 2U * 256U, EARTH_MAX_LEVEL * 256U};
    /* Green is more luminous per step. Keep land at a lower channel value
       so the palette is close to even brightness across coastlines. */
    const led_rgb_q8_t land = {0, 5U * 256U, 0};

    for (size_t i = 0; i < LED_COUNT; ++i) {
        /* The 42 mm ring falls just inside the virtual sphere's silhouette. */
        const float x = earth_led_xy[i][0] / 4260.0f;
        const float y = earth_led_xy[i][1] / 4260.0f;
        const float z = sqrtf(1.0f - x * x - y * y);
        /* A slight tilt keeps the north-south axis visible against the board. */
        const float axis_y = 0.97815f * y + 0.20791f * x;
        const float axis_x = 0.97815f * x - 0.20791f * y;
        const float latitude = asinf(axis_y) * degrees;
        const float longitude = atan2f(axis_x, z) * degrees + meridian;

        const uint8_t coast = ease(land_weight(longitude, latitude));
        const led_rgb_q8_t color = mix_color(ocean, land, coast);
        /* Constant optical compensation in board coordinates. */
        const uint32_t gain = ((uint32_t)earth_fill_drive[i] * 65536U + 127U) / 255U;
        paint_pixel(i, color, multiply_gain(brightness_gain, gain), pixels);
    }
}

void led_animation_render_mode(led_mode_t mode, uint32_t elapsed_ms,
                               led_rgb_t pixels[LED_COUNT])
{
    if (mode == LED_MODE_RIPPLE) {
        const uint32_t cycle_ms = LED_RING_COUNT * WHITE_RING_MS + RED_PAUSE_MS;
        led_animation_render((elapsed_ms % cycle_ms) / WHITE_RING_MS, pixels);
    } else if (mode == LED_MODE_REACTOR) {
        render_reactor(elapsed_ms, pixels);
    } else if (mode == LED_MODE_EARTH) {
        render_earth(elapsed_ms, 65536U, pixels);
    } else {
        led_animation_render(LED_RING_COUNT, pixels);
    }
}

static led_rgb_q8_t input_color(led_rgb_t rgb, unsigned peak)
{
    const unsigned full = peak * 256U;
    return (led_rgb_q8_t) {
        (rgb.red * full + 127U) / 255U,
        (rgb.green * full + 127U) / 255U,
        (rgb.blue * full + 127U) / 255U,
    };
}

static void paint_visible_pixel(size_t index, led_rgb_q8_t color, uint32_t gain_q16,
                                led_rgb_t pixels[LED_COUNT])
{
    paint_pixel(index, color, gain_q16, pixels);
    const uint16_t red_green = color.red > color.green ? color.red : color.green;
    const uint16_t peak = red_green > color.blue ? red_green : color.blue;
    if (gain_q16 && peak && !pixels[index].red && !pixels[index].green && !pixels[index].blue) {
        pixels[index] = (led_rgb_t){color.red == peak, color.green == peak, color.blue == peak};
    }
}

static void paint_visible_ring(unsigned ring_index, led_rgb_q8_t color,
                               uint32_t gain_q16, led_rgb_t pixels[LED_COUNT])
{
    const led_ring_t *ring = &led_rings[ring_index];
    for (size_t i = 0; i < ring->count; ++i) {
        paint_visible_pixel((size_t)ring->numbers[i] - 1U, color, gain_q16, pixels);
    }
}

static void fill_pixels(led_rgb_q8_t color, uint32_t gain_q16,
                        led_rgb_t pixels[LED_COUNT])
{
    for (size_t i = 0; i < LED_COUNT; ++i) {
        paint_visible_pixel(i, color, gain_q16, pixels);
    }
}

static void render_orbit(uint32_t elapsed_ms, led_rgb_q8_t color,
                         uint32_t gain_q16, led_rgb_t pixels[LED_COUNT])
{
    const unsigned peak = REACTOR_MAX_LEVEL * 256U;
    const led_rgb_q8_t white = {peak, peak, peak};
    const uint32_t breath = multiply_gain(gain_q16, breath_gain_q16(elapsed_ms, 5200, 2200, 36045));
    paint_visible_ring(2, color, breath * 35U / 100U, pixels);
    paint_visible_ring(0, mix_color(color, white, 128), breath, pixels);

    for (unsigned ring_index = 1; ring_index <= 3; ring_index += 2) {
        const bool inner = ring_index == 1;
        const led_ring_t *ring = &led_rings[ring_index];
        const uint32_t length = (uint32_t)ring->count * 256U;
        const uint32_t period = inner ? 4200U : 5400U;
        const uint32_t phase = (elapsed_ms % period) * length / period;
        const uint32_t head = inner ? (length - phase) % length : phase;
        const uint32_t opposite = (head + length / 2U) % length;
        const uint32_t radius = inner ? 5U * 256U : 1920U;
        const unsigned base = inner ? 22U : 18U;

        for (size_t i = 0; i < ring->count; ++i) {
            const uint32_t position = (uint32_t)i * 256U;
            const uint8_t a = arc_weight(position, head, length, radius);
            const uint8_t b = arc_weight(position, opposite, length, radius);
            const uint8_t weight = a > b ? a : b;
            const uint8_t tint = inner ? (uint8_t)(weight * 3U / 10U) : weight / 4U;
            const uint32_t gain = gain_q16 * (base * 255U + (100U - base) * weight)
                                  / 25500U;
            paint_visible_pixel((size_t)ring->numbers[i] - 1U, mix_color(color, white, tint), gain, pixels);
        }
    }
}

static led_rgb_q8_t rainbow_color(unsigned hue)
{
    const uint16_t peak = REACTOR_MAX_LEVEL * 256U;
    const uint16_t low = (peak * 16U + 50U) / 100U;
    const unsigned offset = hue % 60U;
    const uint16_t rising = low + (peak - low) * offset / 60U;
    const uint16_t falling = peak - (peak - low) * offset / 60U;
    switch (hue / 60U) {
        case 0: return (led_rgb_q8_t){peak, rising, low};
        case 1: return (led_rgb_q8_t){falling, peak, low};
        case 2: return (led_rgb_q8_t){low, peak, rising};
        case 3: return (led_rgb_q8_t){low, falling, peak};
        case 4: return (led_rgb_q8_t){rising, low, peak};
        default: return (led_rgb_q8_t){peak, low, falling};
    }
}

static void render_rainbow(uint32_t elapsed_ms, uint32_t gain_q16,
                           led_rgb_t pixels[LED_COUNT])
{
    const unsigned base_hue = (elapsed_ms / 22U) % 360U;
    for (unsigned r = 0; r < LED_RING_COUNT; ++r) {
        const led_ring_t *ring = &led_rings[r];
        for (size_t i = 0; i < ring->count; ++i) {
            const unsigned hue = (base_hue + r * 55U + i * 360U / ring->count) % 360U;
            paint_visible_pixel((size_t)ring->numbers[i] - 1U, rainbow_color(hue), gain_q16, pixels);
        }
    }
}

static uint8_t uniform_channel(uint16_t value_q8, uint32_t gain_q16)
{
    return (uint8_t)(((uint32_t)value_q8 * gain_q16 + (1U << 23)) >> 24);
}

static void render_solid_breath(uint32_t elapsed_ms, led_rgb_q8_t color,
                                unsigned percent, led_rgb_t pixels[LED_COUNT])
{
    const uint16_t red_green = color.red > color.green ? color.red : color.green;
    const uint16_t peak = red_green > color.blue ? red_green : color.blue;
    led_rgb_t output = {0};
    if (percent && peak) {
        // Reserve two visible hardware levels at the lowest brightness setting.
        unsigned target_peak = (peak * percent + 50U) / 100U;
        if (target_peak < 2U * 256U) {
            target_peak = 2U * 256U;
        }
        const uint32_t brightness_gain = (target_peak * 65536U + peak / 2U) / peak;
        const uint32_t envelope = breath_gain_q16(elapsed_ms, 4800, 2000, 11796);
        const uint32_t gain = multiply_gain(brightness_gain, envelope);
        output = (led_rgb_t){
            uniform_channel(color.red, gain),
            uniform_channel(color.green, gain),
            uniform_channel(color.blue, gain),
        };
        if (!output.red && !output.green && !output.blue) {
            output = (led_rgb_t){color.red == peak, color.green == peak, color.blue == peak};
        }
    }
    // One sampled RGB value per frame keeps the whole board in the same phase.
    for (size_t i = 0; i < LED_COUNT; ++i) {
        pixels[i] = output;
    }
}

static uint8_t dim_lit_channel(uint8_t level, unsigned percent)
{
    if (!level || !percent) {
        return 0;
    }
    const unsigned scaled = (level * percent + 50U) / 100U;
    return scaled ? (uint8_t)scaled : 1;
}

void led_animation_render_controlled(led_mode_t mode, uint32_t elapsed_ms,
                                     led_rgb_t color, uint8_t brightness,
                                     led_rgb_t pixels[LED_COUNT])
{
    const unsigned percent = brightness > 100 ? 100 : brightness;
    const uint32_t full_gain = 65536U;
    const led_rgb_q8_t rgb = input_color(color, REACTOR_MAX_LEVEL);

    switch (mode) {
        case LED_MODE_EARTH:
            // Keep land and ocean gains fractional until each LED is quantized.
            render_earth(elapsed_ms, (percent * full_gain + 50U) / 100U, pixels);
            return;
        case LED_MODE_RIPPLE:
        case LED_MODE_REACTOR:
            led_animation_render_mode(mode, elapsed_ms, pixels);
            break;
        case LED_MODE_SOLID:
            fill_pixels(rgb, full_gain, pixels);
            break;
        case LED_MODE_BREATHE:
            render_solid_breath(elapsed_ms, rgb, percent, pixels);
            return;
        case LED_MODE_ORBIT:
            render_orbit(elapsed_ms, rgb, full_gain, pixels);
            break;
        case LED_MODE_RAINBOW:
            render_rainbow(elapsed_ms, full_gain, pixels);
            break;
        default:
            led_animation_render_mode(LED_MODE_IDLE, elapsed_ms, pixels);
            break;
    }

    if (percent < 100) {
        for (size_t i = 0; i < LED_COUNT; ++i) {
            pixels[i].red = dim_lit_channel(pixels[i].red, percent);
            pixels[i].green = dim_lit_channel(pixels[i].green, percent);
            pixels[i].blue = dim_lit_channel(pixels[i].blue, percent);
        }
    }
}
