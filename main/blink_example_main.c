#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "led_strip.h"

static const char *TAG = "cube_red_green_bounce";

/* ---------------- Hardware ---------------- */
#define BLINK_GPIO 19
#define NUM_LEDS   1000
#define DELAY_MS   25

/* ---------------- Cube dimensions ---------------- */
#define SIZE_X 10
#define SIZE_Y 10
#define SIZE_Z 10

/* ---------------- Quadrant dimensions ---------------- */
#define QX 5
#define QY 10
#define QZ 5
#define LEDS_PER_QUADRANT (QX * QY * QZ)

static led_strip_handle_t led_strip;

/* ------------------------------------------------------- */
static void configure_led(void)
{
    ESP_LOGI(TAG, "Configuring WS2812 on GPIO %d, LEDs = %d", BLINK_GPIO, NUM_LEDS);

    led_strip_config_t strip_config = {
        .strip_gpio_num = BLINK_GPIO,
        .max_leds = NUM_LEDS,
    };

    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));
    led_strip_clear(led_strip);
}

/* -------------------------------------------------------
 * Quadrants from our view:
 *
 *   Q1 | Q2
 *   ---+---
 *   Q0 | Q3
 * ------------------------------------------------------*/
static int xyz_to_index(int x, int y, int z)
{
    if (x < 0 || x >= SIZE_X || y < 0 || y >= SIZE_Y || z < 0 || z >= SIZE_Z) {
        return -1;
    }

    int quadrant;
    int lx, lz;

    if (x < 5 && z < 5) {
        quadrant = 0;
        lx = x;
        lz = z;
    } else if (x < 5 && z >= 5) {
        quadrant = 1;
        lx = x;
        lz = z - 5;
    } else if (x >= 5 && z >= 5) {
        quadrant = 2;
        lx = x - 5;
        lz = z - 5;
    } else {
        quadrant = 3;
        lx = x - 5;
        lz = z;
    }

    int strip_in_row = ((lz % 2) == 0) ? lx : (QX - 1 - lx);
    int strip = lz * QX + strip_in_row;
    int y_offset = ((strip % 2) == 0) ? y : (QY - 1 - y);

    int index_in_quadrant = strip * QY + y_offset;
    return quadrant * LEDS_PER_QUADRANT + index_in_quadrant;
}

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* -------------------------------------------------------
 * Smooth plane brightness around a floating y position
 * ------------------------------------------------------*/
static float plane_brightness(float py, float plane_y, float thickness)
{
    float d = fabsf(py - plane_y);
    float b = 1.0f - (d / thickness);
    b = clampf(b, 0.0f, 1.0f);

    /* smooth fade curve */
    b = b * b * (3.0f - 2.0f * b);
    return b;
}

/* -------------------------------------------------------
 * Main animation
 *
 * Red layer starts near top, green layer starts near bottom.
 * Both bounce smoothly through the cube.
 *
 * GRB output:
 *   led_strip_set_pixel(..., G, R, B)
 * ------------------------------------------------------*/
void app_main(void)
{
    configure_led();

    float t = 0.0f;

    while (1) {
        /* Floating layer centers in voxel-center coordinates 0.5 .. 9.5 */
        float green_y = 0.8f + 8.4f * (0.5f + 0.5f * sinf(t));
        float red_y   = 9.2f - 8.4f * (0.5f + 0.5f * sinf(t));

        float thickness = 0.9f;

        for (int z = 0; z < SIZE_Z; z++) {
            for (int x = 0; x < SIZE_X; x++) {
                for (int y = 0; y < SIZE_Y; y++) {

                    float py = (float)y + 0.5f;

                    float g_b = plane_brightness(py, green_y, thickness);
                    float r_b = plane_brightness(py, red_y, thickness);

                    /* Moderate brightness */
                    uint8_t green = (uint8_t)(g_b * 80.0f);
                    uint8_t red   = (uint8_t)(r_b * 80.0f);
                    uint8_t blue  = 0;

                    int idx = xyz_to_index(x, y, z);
                    if (idx >= 0 && idx < NUM_LEDS) {
                        /* GRB ordering */
                        led_strip_set_pixel(led_strip, idx, green, red, blue);
                    }
                }
            }
        }

        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(DELAY_MS));

        t += 0.08f;
    }
}