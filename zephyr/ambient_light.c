#include "ambient_light.h"
#include <zephyr/drivers/led.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

// APDS9960 clear-channel counts.
#define NIGHT_BELOW 5
#define NIGHT_PERCENT 8
#define DAY_PERCENT 20
BUILD_ASSERT(NIGHT_PERCENT > 0 && NIGHT_PERCENT < DAY_PERCENT && DAY_PERCENT <= 100);

static const struct device *const leds = DEVICE_DT_GET_ONE(pwm_leds);
#define BACKLIGHT DT_NODE_CHILD_IDX(DT_NODELABEL(disp_bl))

// The APDS9960 driver can wait indefinitely for an interrupt. Keep that wait
// off both the display and system work queues, and expire stale readings.
static atomic_t sample = ATOMIC_INIT(-1);

static void read_light(void *a, void *b, void *c) {
    const struct device *sensor = DEVICE_DT_GET_ONE(avago_apds9960);
    if (!device_is_ready(sensor)) {
        return;
    }

    while (true) {
        struct sensor_value light;
        if (sensor_sample_fetch(sensor) == 0 &&
            sensor_channel_get(sensor, SENSOR_CHAN_LIGHT, &light) == 0) {
            atomic_set(&sample, light.val1);
        }
        k_msleep(400);
    }
}

K_THREAD_DEFINE(light_reader, 1536, read_light, NULL, NULL, NULL,
                K_LOWEST_APPLICATION_THREAD_PRIO, 0, 0);

// Warm the whole screen, including future widget redraws. Preserve red alerts.
static lv_color_t warm_color(const lv_color_filter_dsc_t *filter, lv_color_t color, lv_opa_t opa) {
    lv_color32_t rgb = {.full = lv_color_to32(color)};
    return lv_color_make(rgb.ch.red, rgb.ch.green / 2, rgb.ch.blue / 8);
}

static void refresh_light(lv_timer_t *timer) {
    lv_obj_t *label = timer->user_data;
    static bool night;
    static bool previous_dark;
    static int previous = -1;
    static int64_t last_valid;
    int level = atomic_set(&sample, -1);

    if (level >= 0) {
        last_valid = k_uptime_get();
    } else if (k_uptime_get() - last_valid < 2000) {
        return;
    }

    if (level != previous) {
        previous = level;
        if (level < 0) {
            lv_label_set_text(label, "Light --");
        } else {
            lv_label_set_text_fmt(label, "Light %d", level);
        }
    }

    // Ignore a single dark sample, but restore daylight on the first bright one.
    bool dark = level >= 0 && level < NIGHT_BELOW;
    bool next = dark && previous_dark;
    previous_dark = dark;
    if (next != night &&
        led_set_brightness(leds, BACKLIGHT, next ? NIGHT_PERCENT : DAY_PERCENT) == 0) {
        night = next;
        lv_obj_set_style_color_filter_opa(lv_obj_get_parent(label),
                                          night ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
}

void ambient_light_init(lv_obj_t *screen) {
    static lv_color_filter_dsc_t filter;
    lv_color_filter_dsc_init(&filter, warm_color);
    lv_obj_set_style_color_filter_dsc(screen, &filter, 0);
    lv_obj_set_style_color_filter_opa(screen, LV_OPA_TRANSP, 0);
    led_set_brightness(leds, BACKLIGHT, DAY_PERCENT);

    lv_obj_t *label = lv_label_create(screen);
    lv_obj_set_style_text_color(label, lv_color_white(), 0);
    lv_label_set_text(label, "Light --");
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 3);
    lv_timer_create(refresh_light, 250, label);
}
