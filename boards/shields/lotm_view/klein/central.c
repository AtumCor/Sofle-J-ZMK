// Left half. Coalesce activity, never send graphics or individual keycodes.
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);
#include <zmk/ble.h>
#include <zmk/keymap.h>
#include <zmk/usb.h>
#include <zmk/wpm.h>
#include <zmk/split/central.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include "config.h"

static atomic_t last_input, has_typed, emblem;
static void transmit(struct k_work *work);
static void toggle(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(klein_tx, transmit);
K_WORK_DELAYABLE_DEFINE(klein_hold, toggle);

static bool thumb_pair(void) {
    return zmk_keymap_layer_active(1) && zmk_keymap_layer_active(2);
}

static void toggle(struct k_work *work) {
    if (thumb_pair()) {
        atomic_xor(&emblem, 1);
        k_work_reschedule(&klein_tx, K_NO_WAIT);
    }
}

static void transmit(struct k_work *work) {
    uint32_t age = k_uptime_get_32() - (uint32_t)atomic_get(&last_input);
    bool usb = zmk_usb_get_conn_state() == ZMK_USB_CONN_HID;
    bool typing = age < K_TYPE_MS && atomic_get(&has_typed);
    uint32_t word = (zmk_keymap_highest_layer_active() & 15u) |
        ((usb || zmk_ble_active_profile_is_connected()) ? K_HOST : 0) |
        (usb ? K_USB : 0) | (typing ? K_TYPING : 0) |
        (atomic_get(&emblem) ? K_EMBLEM : 0) |
        (age >= K_SLEEP_MS ? K_ASLEEP : 0) |
        ((uint32_t)zmk_wpm_get_state() << K_WPM_SHIFT);
    struct zmk_behavior_binding cmd = {
        .behavior_dev = DEVICE_DT_NAME(DT_NODELABEL(klein_rx)),
        .param1 = word, .param2 = K_MAGIC,
    };
    struct zmk_behavior_binding_event ev = {.timestamp = k_uptime_get(), .source = UINT8_MAX};
    // The Sofle-J has a single peripheral at slot zero.
    zmk_split_central_invoke_behavior(0, &cmd, ev, true);
    k_work_schedule(&klein_tx, K_MSEC(typing ? MIN(400u, K_TYPE_MS - age) : K_HEARTBEAT_MS));
}

static int klein_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *key = as_zmk_keycode_state_changed(eh);
    if (key) {
        if (key->state) {
            uint32_t now = k_uptime_get_32();
            uint32_t gap = now - (uint32_t)atomic_set(&last_input, now);
            atomic_set(&has_typed, 1);
            if (gap >= K_TYPE_MS || k_work_delayable_remaining_get(&klein_tx) >
                k_ms_to_ticks_ceil32(410)) {
                k_work_reschedule(&klein_tx, K_MSEC(20));
            }
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
    if (as_zmk_layer_state_changed(eh)) {
        atomic_set(&last_input, k_uptime_get_32());
        atomic_set(&has_typed, 0);
        if (thumb_pair()) {
            k_work_schedule(&klein_hold, K_MSEC(K_TOGGLE_MS));
        } else {
            k_work_cancel_delayable(&klein_hold);
        }
    }
    k_work_reschedule(&klein_tx, K_MSEC(15));
    return ZMK_EV_EVENT_BUBBLE;
}
ZMK_LISTENER(klein_status, klein_listener);
ZMK_SUBSCRIPTION(klein_status, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(klein_status, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(klein_status, zmk_usb_conn_state_changed);
ZMK_SUBSCRIPTION(klein_status, zmk_ble_active_profile_changed);

static int start_sync(void) {
    k_work_schedule(&klein_tx, K_MSEC(1200));
    return 0;
}
SYS_INIT(start_sync, APPLICATION, 99);
