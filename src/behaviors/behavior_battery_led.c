#define DT_DRV_COMPAT zmk_behavior_battery_led

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <errno.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/battery.h>
#include <zmk/ble.h>
#include <zmk/usb.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) && defined(CONFIG_ZMK_CUSTOM_SETTINGS)
#include <cormoran/zmk/custom_settings.h>
#include <zmk/keymap.h>
#include <zmk/events/layer_state_changed.h>
#if defined(CONFIG_ZMK_CUSTOM_SETTINGS_STUDIO_RPC) && defined(CONFIG_ZMK_STUDIO_RPC)
#include <zmk/studio/custom.h>
#endif
#define CHAMPAD_LED_SETTINGS 1
#else
#define CHAMPAD_LED_SETTINGS 0
#endif

/*
 * Champad nano Battery / Status LED behavior
 *
 * XIAO nRF52840 onboard RGB USER LED:
 *   led0 / Red   = P0.26 GPIO_ACTIVE_LOW
 *   led1 / Green = P0.30 GPIO_ACTIVE_LOW
 *   led2 / Blue  = P0.06 GPIO_ACTIVE_LOW
 *
 * gpio_pin_set_dt() respects GPIO_ACTIVE_LOW:
 *   logical 1 = ON
 *   logical 0 = OFF
 */

#define LED_MODE_BATTERY     0
#define LED_MODE_CHECK       1
#define LED_MODE_DRAW        2
#define LED_MODE_DEFAULT     3
#define LED_MODE_KANA        4
#define LED_MODE_EISU        5

enum led_color {
    LED_COLOR_OFF,
    LED_COLOR_RED,
    LED_COLOR_GREEN,
    LED_COLOR_BLUE,
    LED_COLOR_YELLOW,
    LED_COLOR_CYAN,
    LED_COLOR_PURPLE,
    LED_COLOR_WHITE,
};

enum led_pattern {
    LED_PATTERN_NONE,
    LED_PATTERN_BATTERY_BLINK,
    LED_PATTERN_CHECK,
    LED_PATTERN_TRIPLE,
    LED_PATTERN_SINGLE,
    LED_PATTERN_CUSTOM,
};


/* Runtime settings use the generic DYA custom-settings RPC. Each setting is
 * namespaced; the discovery-only subsystem has no bespoke RPC commands. */
#if CHAMPAD_LED_SETTINGS
#if defined(CONFIG_ZMK_CUSTOM_SETTINGS_STUDIO_RPC) && defined(CONFIG_ZMK_STUDIO_RPC)
static struct zmk_rpc_custom_subsystem_meta champad_led_meta = {
    .security = ZMK_STUDIO_RPC_HANDLER_UNSECURED,
};
ZMK_RPC_CUSTOM_SUBSYSTEM(champad_led, &champad_led_meta, champad_led_no_direct_rpc);
static bool champad_led_no_direct_rpc(const zmk_custom_CallRequest *req, pb_callback_t *res) {
    ARG_UNUSED(req);
    ARG_UNUSED(res);
    return false;
}
#endif
#define LED_SETTING(name, key, initial, lo, hi) \
    ZMK_CUSTOM_SETTING_DEFINE(name, "champad_led", key, \
        ZMK_CUSTOM_SETTING_VALUE_TYPE_INT32, ZMK_CUSTOM_SETTING_VALUE_INT32(initial), \
        ZMK_CUSTOM_SETTING_CONFIDENTIALITY_RPC_PUBLIC, \
        ZMK_CUSTOM_SETTING_PERMISSION_UNSECURE, ZMK_CUSTOM_SETTING_PERMISSION_UNSECURE, \
        ZMK_CUSTOM_SETTING_RANGE_INT32(lo, hi))
LED_SETTING(champad_ble_count, "ble_count", 3, 0, 10);
LED_SETTING(champad_ble_interval_ms, "ble_interval_ms", 120, 50, 1000);
LED_SETTING(champad_ble_color, "ble_color", 3, 0, 7);
LED_SETTING(champad_usb_count, "usb_count", 3, 0, 10);
LED_SETTING(champad_usb_interval_ms, "usb_interval_ms", 120, 50, 1000);
LED_SETTING(champad_usb_color, "usb_color", 3, 0, 7);
LED_SETTING(champad_battery_count, "battery_count", 6, 0, 10);
LED_SETTING(champad_battery_interval_ms, "battery_interval_ms", 250, 50, 1000);
LED_SETTING(champad_layer_count, "layer_count", 3, 0, 10);
LED_SETTING(champad_layer_interval_ms, "layer_interval_ms", 120, 50, 1000);
/* 0: transition blink, 1: steady while the layer is active. */
LED_SETTING(champad_layer_mode, "layer_mode", 1, 0, 1);
/* 0 preserves each behavior's original tapping term. */
LED_SETTING(champad_tapping_term_ms, "tapping_term_ms", 0, 0, 1000);
LED_SETTING(champad_battery_70_100_color, "battery_70_100_color", 3, 0, 7);
LED_SETTING(champad_battery_40_69_color, "battery_40_69_color", 2, 0, 7);
LED_SETTING(champad_battery_20_39_color, "battery_20_39_color", 4, 0, 7);
LED_SETTING(champad_battery_0_19_color, "battery_0_19_color", 1, 0, 7);
LED_SETTING(champad_layer_0_color, "layer_0_color", 0, 0, 7);
LED_SETTING(champad_layer_1_color, "layer_1_color", 0, 0, 7);
LED_SETTING(champad_layer_2_color, "layer_2_color", 0, 0, 7);
LED_SETTING(champad_layer_3_color, "layer_3_color", 0, 0, 7);
LED_SETTING(champad_layer_4_color, "layer_4_color", 0, 0, 7);
LED_SETTING(champad_layer_5_color, "layer_5_color", 0, 0, 7);
LED_SETTING(champad_layer_6_color, "layer_6_color", 0, 0, 7);
LED_SETTING(champad_layer_7_color, "layer_7_color", 0, 0, 7);

static int32_t read_led_setting(const struct zmk_custom_setting *setting, int32_t fallback,
                                int32_t lo, int32_t hi) {
    int32_t value;
    if (zmk_custom_setting_get_int32(setting, &value) != 0 || value < lo || value > hi) {
        return fallback;
    }
    return value;
}
#define LED_GET(name, fallback, lo, hi) read_led_setting(&champad_##name, fallback, lo, hi)
#else
#define LED_GET(name, fallback, lo, hi) (fallback)
#endif

/* Called by the upstream hold-tap driver at the start of each press. */
int champad_runtime_tapping_term_ms(int fallback) {
    int value = LED_GET(tapping_term_ms, 0, 0, 1000);
    return value == 0 ? fallback : (value < 50 ? 50 : value);
}

#if CHAMPAD_LED_SETTINGS
static const struct zmk_custom_setting *const layer_colors[] = {
    &champad_layer_0_color, &champad_layer_1_color, &champad_layer_2_color,
    &champad_layer_3_color, &champad_layer_4_color, &champad_layer_5_color,
    &champad_layer_6_color, &champad_layer_7_color,
};
static uint8_t active_layer_id(void) {
    return zmk_keymap_layer_index_to_id(zmk_keymap_highest_layer_active());
}
#endif

static enum led_color resting_color(void) {
#if CHAMPAD_LED_SETTINGS
    uint8_t id = active_layer_id();
    if (LED_GET(layer_mode, 1, 0, 1) == 1 && id < ARRAY_SIZE(layer_colors)) {
        return read_led_setting(layer_colors[id], 0, 0, 7);
    }
#endif
    return LED_COLOR_OFF;
}

static const struct gpio_dt_spec led_red = GPIO_DT_SPEC_GET(DT_NODELABEL(led0), gpios);
static const struct gpio_dt_spec led_green = GPIO_DT_SPEC_GET(DT_NODELABEL(led1), gpios);
static const struct gpio_dt_spec led_blue = GPIO_DT_SPEC_GET(DT_NODELABEL(led2), gpios);

static struct k_work_delayable led_work;

static enum led_pattern current_pattern = LED_PATTERN_NONE;
static enum led_color current_color = LED_COLOR_OFF;
static int step = 0;
static int custom_steps = 0;
static int custom_interval = 120;
K_MUTEX_DEFINE(led_state_lock);

static void show_color(enum led_color color) {
    gpio_pin_set_dt(&led_red, 0);
    gpio_pin_set_dt(&led_green, 0);
    gpio_pin_set_dt(&led_blue, 0);

    switch (color) {
    case LED_COLOR_RED:
        gpio_pin_set_dt(&led_red, 1);
        break;

    case LED_COLOR_GREEN:
        gpio_pin_set_dt(&led_green, 1);
        break;

    case LED_COLOR_BLUE:
        gpio_pin_set_dt(&led_blue, 1);
        break;

    case LED_COLOR_YELLOW:
        gpio_pin_set_dt(&led_red, 1);
        gpio_pin_set_dt(&led_green, 1);
        break;

    case LED_COLOR_CYAN:
        gpio_pin_set_dt(&led_green, 1);
        gpio_pin_set_dt(&led_blue, 1);
        break;

    case LED_COLOR_PURPLE:
        gpio_pin_set_dt(&led_red, 1);
        gpio_pin_set_dt(&led_blue, 1);
        break;

    case LED_COLOR_WHITE:
        gpio_pin_set_dt(&led_red, 1);
        gpio_pin_set_dt(&led_green, 1);
        gpio_pin_set_dt(&led_blue, 1);
        break;

    case LED_COLOR_OFF:
    default:
        break;
    }
}

static enum led_color battery_color_from_percent(uint8_t percent) {
    if (percent >= 70) {
        return LED_GET(battery_70_100_color, LED_COLOR_BLUE, 0, 7);
    } else if (percent >= 40) {
        return LED_GET(battery_40_69_color, LED_COLOR_GREEN, 0, 7);
    } else if (percent >= 20) {
        return LED_GET(battery_20_39_color, LED_COLOR_YELLOW, 0, 7);
    } else {
        return LED_GET(battery_0_19_color, LED_COLOR_RED, 0, 7);
    }
}

static void led_work_locked(void) {
    switch (current_pattern) {
    case LED_PATTERN_BATTERY_BLINK:
        /*
         * 3 seconds total:
         * 250ms x 12 steps = about 3 seconds
         */
        if (step >= 12) {
            show_color(resting_color());
            current_pattern = LED_PATTERN_NONE;
            return;
        }

        if ((step % 2) == 0) {
            show_color(current_color);
        } else {
            show_color(LED_COLOR_OFF);
        }

        step++;
        k_work_reschedule(&led_work, K_MSEC(250));
        break;

    case LED_PATTERN_CHECK:
        /*
         * LED check:
         * white/all colors -> red -> green -> blue -> yellow -> cyan -> purple -> off
         * about 0.5s each
         */
        switch (step) {
        case 0:
            show_color(LED_COLOR_WHITE);
            break;
        case 1:
            show_color(LED_COLOR_RED);
            break;
        case 2:
            show_color(LED_COLOR_GREEN);
            break;
        case 3:
            show_color(LED_COLOR_BLUE);
            break;
        case 4:
            show_color(LED_COLOR_YELLOW);
            break;
        case 5:
            show_color(LED_COLOR_CYAN);
            break;
        case 6:
            show_color(LED_COLOR_PURPLE);
            break;
        default:
            show_color(resting_color());
            current_pattern = LED_PATTERN_NONE;
            return;
        }

        step++;
        k_work_reschedule(&led_work, K_MSEC(500));
        break;

    case LED_PATTERN_TRIPLE:
        /*
         * short triple blink:
         * ON/OFF x 3
         */
        if (step >= 6) {
            show_color(resting_color());
            current_pattern = LED_PATTERN_NONE;
            return;
        }

        if ((step % 2) == 0) {
            show_color(current_color);
        } else {
            show_color(LED_COLOR_OFF);
        }

        step++;
        k_work_reschedule(&led_work, K_MSEC(120));
        break;

    case LED_PATTERN_SINGLE:
        /*
         * single blink:
         * ON -> OFF
         */
        if (step == 0) {
            show_color(current_color);
            step++;
            k_work_reschedule(&led_work, K_MSEC(350));
        } else {
            show_color(resting_color());
            current_pattern = LED_PATTERN_NONE;
        }
        break;

    case LED_PATTERN_CUSTOM:
        if (step >= custom_steps) {
            show_color(resting_color());
            current_pattern = LED_PATTERN_NONE;
            return;
        }
        show_color((step % 2) == 0 ? current_color : LED_COLOR_OFF);
        step++;
        k_work_reschedule(&led_work, K_MSEC(custom_interval));
        break;

    case LED_PATTERN_NONE:
    default:
        show_color(resting_color());
        current_pattern = LED_PATTERN_NONE;
        return;
    }
}

static void led_work_handler(struct k_work *work) {
    ARG_UNUSED(work);
    k_mutex_lock(&led_state_lock, K_FOREVER);
    led_work_locked();
    k_mutex_unlock(&led_state_lock);
}

static void start_pattern(enum led_pattern pattern, enum led_color color) {
    k_mutex_lock(&led_state_lock, K_FOREVER);
    current_pattern = pattern;
    current_color = color;
    step = 0;

    k_work_reschedule(&led_work, K_NO_WAIT);
    k_mutex_unlock(&led_state_lock);
}

static void start_custom_pattern(enum led_color color, int count, int interval) {
    /* Off / zero means no notification, not cancellation of another event. */
    if (color == LED_COLOR_OFF || count == 0) {
        return;
    }
    k_mutex_lock(&led_state_lock, K_FOREVER);
    current_pattern = LED_PATTERN_CUSTOM;
    current_color = color;
    custom_steps = count * 2;
    custom_interval = interval;
    step = 0;
    k_work_reschedule(&led_work, K_NO_WAIT);
    k_mutex_unlock(&led_state_lock);
}

/* Notify only on transition to a connected transport, not on USB power alone. */
#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
static bool ble_was_connected;
static bool usb_was_ready;
#endif
static bool status_led_initialized;

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) && (defined(CONFIG_ZMK_BLE) || defined(CONFIG_ZMK_USB))
static int connection_status_listener(const zmk_event_t *eh) {
    if (!status_led_initialized) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    bool ble_connected = false;
    bool usb_ready = false;
#if defined(CONFIG_ZMK_BLE)
    ble_connected = zmk_ble_active_profile_is_connected();
#endif
#if defined(CONFIG_ZMK_USB)
    usb_ready = zmk_usb_get_conn_state() == ZMK_USB_CONN_HID;
#endif
    bool new_ble = ble_connected && !ble_was_connected;
    bool new_usb = usb_ready && !usb_was_ready;
    ble_was_connected = ble_connected;
    usb_was_ready = usb_ready;
    if (new_usb) {
        start_custom_pattern(LED_GET(usb_color, LED_COLOR_BLUE, 0, 7),
                             LED_GET(usb_count, 3, 0, 10),
                             LED_GET(usb_interval_ms, 120, 50, 1000));
    } else if (new_ble) {
        start_custom_pattern(LED_GET(ble_color, LED_COLOR_BLUE, 0, 7),
                             LED_GET(ble_count, 3, 0, 10),
                             LED_GET(ble_interval_ms, 120, 50, 1000));
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(champad_connection_status, connection_status_listener);
#if defined(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(champad_connection_status, zmk_ble_active_profile_changed);
#endif
#if defined(CONFIG_ZMK_USB)
ZMK_SUBSCRIPTION(champad_connection_status, zmk_usb_conn_state_changed);
#endif
#endif


#if CHAMPAD_LED_SETTINGS
static uint8_t previous_layer_id;
static int champad_layer_listener(const zmk_event_t *eh) {
    ARG_UNUSED(eh);
    if (!status_led_initialized) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    uint8_t id = active_layer_id();
    if (id == previous_layer_id || id >= ARRAY_SIZE(layer_colors)) {
        return ZMK_EV_EVENT_BUBBLE;
    }
    previous_layer_id = id;
    if (LED_GET(layer_mode, 1, 0, 1) == 1) {
        /* Do not interrupt a battery or connection notification. Its last
         * step restores the current layer's steady color. */
        k_mutex_lock(&led_state_lock, K_FOREVER);
        if (current_pattern == LED_PATTERN_NONE) {
            k_work_reschedule(&led_work, K_NO_WAIT);
        }
        k_mutex_unlock(&led_state_lock);
    } else {
        int32_t color = read_led_setting(layer_colors[id], 0, 0, 7);
        start_custom_pattern(color, LED_GET(layer_count, 3, 0, 10),
                             LED_GET(layer_interval_ms, 120, 50, 1000));
    }
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(champad_layer_led, champad_layer_listener);
ZMK_SUBSCRIPTION(champad_layer_led, zmk_layer_state_changed);
#endif

static int on_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    switch (binding->param1) {
    case LED_MODE_BATTERY: {
        uint8_t percent = zmk_battery_state_of_charge();
        start_custom_pattern(battery_color_from_percent(percent),
                             LED_GET(battery_count, 6, 0, 10),
                             LED_GET(battery_interval_ms, 250, 50, 1000));
        break;
    }

    case LED_MODE_CHECK:
        start_pattern(LED_PATTERN_CHECK, LED_COLOR_WHITE);
        break;

    case LED_MODE_DRAW:
        start_pattern(LED_PATTERN_TRIPLE, LED_COLOR_WHITE);
        break;

    case LED_MODE_DEFAULT:
        start_pattern(LED_PATTERN_TRIPLE, LED_COLOR_GREEN);
        break;

    case LED_MODE_KANA:
        start_pattern(LED_PATTERN_SINGLE, LED_COLOR_GREEN);
        break;

    case LED_MODE_EISU:
        start_pattern(LED_PATTERN_SINGLE, LED_COLOR_BLUE);
        break;

    default:
        start_pattern(LED_PATTERN_SINGLE, LED_COLOR_RED);
        break;
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_keymap_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static int behavior_battery_led_init(const struct device *dev) {
    if (!device_is_ready(led_red.port) ||
        !device_is_ready(led_green.port) ||
        !device_is_ready(led_blue.port)) {
        return -ENODEV;
    }

    gpio_pin_configure_dt(&led_red, GPIO_OUTPUT_INACTIVE);
    gpio_pin_configure_dt(&led_green, GPIO_OUTPUT_INACTIVE);
    gpio_pin_configure_dt(&led_blue, GPIO_OUTPUT_INACTIVE);

    show_color(LED_COLOR_OFF);

    k_work_init_delayable(&led_work, led_work_handler);
    status_led_initialized = true;

    return 0;
}

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_value_metadata led_mode_values[] = {
    {.display_name = "Battery check", .value = LED_MODE_BATTERY, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE},
    {.display_name = "LED test", .value = LED_MODE_CHECK, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE},
    {.display_name = "White triple blink", .value = LED_MODE_DRAW, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE},
    {.display_name = "Green triple blink", .value = LED_MODE_DEFAULT, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE},
    {.display_name = "Green single blink", .value = LED_MODE_KANA, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE},
    {.display_name = "Blue single blink", .value = LED_MODE_EISU, .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE},
};
static const struct behavior_parameter_metadata_set led_mode_sets[] = {{
    .param1_values = led_mode_values,
    .param1_values_len = ARRAY_SIZE(led_mode_values),
}};
static const struct behavior_parameter_metadata led_mode_metadata = {
    .sets_len = ARRAY_SIZE(led_mode_sets),
    .sets = led_mode_sets,
};
#endif

static const struct behavior_driver_api behavior_battery_led_driver_api = {
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &led_mode_metadata,
#endif
    .binding_pressed = on_keymap_binding_pressed,
    .binding_released = on_keymap_binding_released,
};

#define BATTERY_LED_INST(n)                                                                    \
    BEHAVIOR_DT_INST_DEFINE(n, behavior_battery_led_init, NULL, NULL, NULL, POST_KERNEL,        \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_battery_led_driver_api);

DT_INST_FOREACH_STATUS_OKAY(BATTERY_LED_INST)
