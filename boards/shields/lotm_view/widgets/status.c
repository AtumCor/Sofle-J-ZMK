#include <stdio.h>
/*
 *
 * Copyright (c) 2025 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 */

#include <zephyr/kernel.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/battery.h>
#include <zmk/display.h>
#include "status.h"
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/wpm_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/usb.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/keymap.h>
#include <zmk/wpm.h>

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct output_status_state {
    struct zmk_endpoint_instance selected_endpoint;
    int active_profile_index;
    bool active_profile_connected;
    bool active_profile_bonded;
    bool profiles_connected[NICEVIEW_PROFILE_COUNT];
    bool profiles_bonded[NICEVIEW_PROFILE_COUNT];
};

struct layer_status_state {
    zmk_keymap_layer_index_t index;
    const char *label;
};

struct wpm_status_state {
    uint8_t wpm;
};

/* LOTM central display, based on ZMK v0.3.0 nice!view. */
static const uint8_t lotm_skyline_map[] = {
    0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0xff,
    0xbf, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfd, 0xff, 0xff, 0xff, 0xfa, 0xbf, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0x80, 0x03, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 0x00, 0x00, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xf8, 0xa4, 0x84, 0x3f, 0xff, 0xff, 0xff, 0xff, 0xe3, 0x28, 0x12, 0x1f, 0xff, 0xff,
    0xff, 0xff, 0xee, 0x7d, 0x06, 0x0f, 0xff, 0xbf, 0xff, 0xff, 0x9f, 0xd2, 0x06, 0x27, 0xff, 0xff,
    0xff, 0xff, 0xbf, 0xe0, 0x47, 0x03, 0xf6, 0xff, 0xff, 0xff, 0x7b, 0x69, 0x16, 0x43, 0xff, 0xff,
    0xff, 0xef, 0x7f, 0xe1, 0x2f, 0x49, 0xff, 0xff, 0xff, 0xfe, 0xf7, 0x34, 0x1f, 0xc1, 0xff, 0xff,
    0xfe, 0xbf, 0xf7, 0xc1, 0x3f, 0xc6, 0xff, 0xff, 0xfd, 0xbe, 0xff, 0x5a, 0x39, 0xd2, 0xff, 0x7f,
    0xf7, 0xcf, 0xf7, 0xa4, 0x32, 0xc4, 0xff, 0xff, 0xff, 0xf4, 0x7c, 0xb4, 0x98, 0xc6, 0xfb, 0x7f,
    0xff, 0xfb, 0x2a, 0x94, 0x39, 0xc6, 0xff, 0xfe, 0xff, 0xff, 0xd5, 0x16, 0x7f, 0xe6, 0x7e, 0xfb,
    0xbf, 0xff, 0xfa, 0x55, 0x3f, 0xd6, 0xff, 0xbf, 0xff, 0xef, 0xec, 0x5e, 0xae, 0xdb, 0x7d, 0xff,
    0xdb, 0xbf, 0x59, 0x7f, 0xdb, 0xef, 0xaf, 0xbf, 0xfd, 0xff, 0xee, 0x7f, 0xfd, 0xff, 0xba, 0xdf,
    0xff, 0xfe, 0xbd, 0x7f, 0xf7, 0xff, 0xb7, 0xfd, 0xfe, 0xab, 0xdf, 0xfb, 0x7f, 0xff, 0xf7, 0xef,
    0xff, 0xbd, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xeb, 0xff, 0xeb, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfd, 0x3f, 0xff, 0xff, 0xff
};
static const lv_img_dsc_t lotm_skyline = {
    .header.cf = LV_IMG_CF_INDEXED_1BIT,
    .header.w = 64, .header.h = 28,
    .data_size = sizeof(lotm_skyline_map), .data = lotm_skyline_map,
};

static void lotm_rule(lv_obj_t *canvas, int y) {
    lv_draw_line_dsc_t d;
    init_line_dsc(&d, LVGL_FOREGROUND, 1);
    lv_point_t a[] = {{3,y},{29,y}};
    lv_point_t b[] = {{38,y},{64,y}};
    lv_point_t diamond[] = {{31,y},{34,y-2},{36,y},{34,y+2},{31,y}};
    lv_canvas_draw_line(canvas, a, 2, &d);
    lv_canvas_draw_line(canvas, b, 2, &d);
    lv_canvas_draw_line(canvas, diamond, 5, &d);
}

static void lotm_clear(lv_obj_t *canvas) {
    lv_canvas_fill_bg(canvas, LVGL_BACKGROUND, LV_OPA_COVER);
}

static void draw_top(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 0);
    lotm_clear(canvas);
    lv_draw_label_dsc_t label, small, big;
    init_label_dsc(&label, LVGL_FOREGROUND, &lv_font_montserrat_12, LV_TEXT_ALIGN_RIGHT);
    init_label_dsc(&small, LVGL_FOREGROUND, &lv_font_unscii_8, LV_TEXT_ALIGN_LEFT);
    init_label_dsc(&big, LVGL_FOREGROUND, &lv_font_montserrat_16, LV_TEXT_ALIGN_RIGHT);
    draw_battery(canvas, state);
    char percent[6];
    snprintf(percent, sizeof(percent), "%u%%", (unsigned)state->battery);
    lv_canvas_draw_text(canvas, 34, 1, 34, &label, percent);
    lv_draw_img_dsc_t img;
    lv_draw_img_dsc_init(&img);
    lv_canvas_draw_img(canvas, 2, 18, &lotm_skyline, &img);
    lotm_rule(canvas, 48);
    char wpm[5];
    snprintf(wpm, sizeof(wpm), "%u", (unsigned)state->wpm[9]);
    lv_canvas_draw_text(canvas, 3, 55, 26, &small, "WPM");
    lv_canvas_draw_text(canvas, 28, 49, 36, &big, wpm);
    rotate_canvas(canvas, cbuf);
}

static void draw_middle(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 1);
    lotm_clear(canvas);
    lv_draw_line_dsc_t line;
    init_line_dsc(&line, LVGL_FOREGROUND, 1);
    // Preserve the stock ten-sample WPM history, with dynamic range.
    int min = 255, max = 0;
    for (int i = 0; i < 10; i++) {
        if (state->wpm[i] < min) min = state->wpm[i];
        if (state->wpm[i] > max) max = state->wpm[i];
    }
    int range = MAX(1, max - min);
    lv_point_t points[10];
    for (int i = 0; i < 10; i++) {
        points[i].x = 3 + 7 * i;
        points[i].y = 27 - (state->wpm[i] - min) * 24 / range;
    }
    lv_canvas_draw_line(canvas, points, 10, &line);
    lv_point_t axis[] = {{2,2},{2,28},{66,28}};
    lv_canvas_draw_line(canvas, axis, 3, &line);
    lotm_rule(canvas, 31);

    // Active host transport, not merely whether a cable supplies power.
    int active = 2;
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    if (state->selected_endpoint.transport == ZMK_TRANSPORT_USB && zmk_usb_is_hid_ready()) {
        active = 1;
    }
#endif
    if (state->selected_endpoint.transport == ZMK_TRANSPORT_BLE && state->active_profile_connected) {
        active = 0;
    }
    const char *icons[] = { LV_SYMBOL_BLUETOOTH, LV_SYMBOL_USB, LV_SYMBOL_CLOSE };
    lv_draw_label_dsc_t icon, inverse;
    init_label_dsc(&icon, LVGL_FOREGROUND, &lv_font_montserrat_12, LV_TEXT_ALIGN_CENTER);
    init_label_dsc(&inverse, LVGL_BACKGROUND, &lv_font_montserrat_12, LV_TEXT_ALIGN_CENTER);
    lv_draw_rect_dsc_t fill;
    init_rect_dsc(&fill, LVGL_FOREGROUND);
    fill.radius = 2;
    for (int i = 0; i < 3; i++) {
        int x = 3 + i * 22;
        if (i == active) lv_canvas_draw_rect(canvas, x, 35, 18, 15, &fill);
        lv_canvas_draw_text(canvas, x, 35, 18, i == active ? &inverse : &icon, icons[i]);
    }
    lotm_rule(canvas, 53);
    lv_draw_label_dsc_t digit, digit_inverse;
    init_label_dsc(&digit, LVGL_FOREGROUND, &lv_font_unscii_8, LV_TEXT_ALIGN_CENTER);
    init_label_dsc(&digit_inverse, LVGL_BACKGROUND, &lv_font_unscii_8, LV_TEXT_ALIGN_CENTER);
    lv_draw_rect_dsc_t circle, ring;
    init_rect_dsc(&circle, LVGL_FOREGROUND);
    circle.radius = LV_RADIUS_CIRCLE;
    init_rect_dsc(&ring, LVGL_BACKGROUND);
    ring.radius = LV_RADIUS_CIRCLE;
    ring.border_width = 1;
    ring.border_color = LVGL_FOREGROUND;
    for (int i = 0; i < NICEVIEW_PROFILE_COUNT; i++) {
        int x = 2 + i * 13;
        bool selected = (i == state->active_profile_index);
        lv_canvas_draw_rect(canvas, x, 56, 11, 11, selected ? &circle : &ring);
        char label[2] = { '1' + i, '\0' };
        lv_canvas_draw_text(canvas, x, 57, 11, selected ? &digit_inverse : &digit, label);
    }
    rotate_canvas(canvas, cbuf);
}

static void draw_bottom(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 2);
    lotm_clear(canvas);
    lv_draw_label_dsc_t label;
    init_label_dsc(&label, LVGL_FOREGROUND, &lv_font_unscii_8, LV_TEXT_ALIGN_CENTER);
    char text[12];
    if (state->layer_label && state->layer_label[0]) {
        snprintf(text, sizeof(text), "%.8s", state->layer_label);
    } else {
        snprintf(text, sizeof(text), "LAYER %u", (unsigned)state->layer_index);
    }
    lv_canvas_draw_text(canvas, 0, 1, 68, &label, text);
    // Tiny open book ornament; the bottom canvas exposes only 24 rows.
    lv_draw_line_dsc_t d;
    init_line_dsc(&d, LVGL_FOREGROUND, 1);
    lv_point_t book[] = {{21,20},{24,14},{29,14},{34,17},{39,14},{44,14},{47,20},{39,19},{34,22},{29,19},{21,20}};
    lv_point_t spine[] = {{34,17},{34,22}};
    lv_point_t left[] = {{3,20},{18,20}};
    lv_point_t right[] = {{50,20},{64,20}};
    lv_canvas_draw_line(canvas, book, 11, &d);
    lv_canvas_draw_line(canvas, spine, 2, &d);
    lv_canvas_draw_line(canvas, left, 2, &d);
    lv_canvas_draw_line(canvas, right, 2, &d);
    rotate_canvas(canvas, cbuf);
}

static void set_battery_status(struct zmk_widget_status *widget,
                               struct battery_status_state state) {
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    widget->state.charging = state.usb_present;
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

    widget->state.battery = state.level;

    draw_top(widget->obj, widget->cbuf, &widget->state);
}

static void battery_status_update_cb(struct battery_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_battery_status(widget, state); }
}

static struct battery_status_state battery_status_get_state(const zmk_event_t *eh) {
    const struct zmk_battery_state_changed *ev = as_zmk_battery_state_changed(eh);

    return (struct battery_status_state){
        .level = (ev != NULL) ? ev->state_of_charge : zmk_battery_state_of_charge(),
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
        .usb_present = zmk_usb_is_powered(),
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */
    };
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_battery_status, struct battery_status_state,
                            battery_status_update_cb, battery_status_get_state)

ZMK_SUBSCRIPTION(widget_battery_status, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_battery_status, zmk_usb_conn_state_changed);
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

static void set_output_status(struct zmk_widget_status *widget,
                              const struct output_status_state *state) {
    widget->state.selected_endpoint = state->selected_endpoint;
    widget->state.active_profile_index = state->active_profile_index;
    widget->state.active_profile_connected = state->active_profile_connected;
    widget->state.active_profile_bonded = state->active_profile_bonded;
    for (int i = 0; i < NICEVIEW_PROFILE_COUNT; ++i) {
        widget->state.profiles_connected[i] = state->profiles_connected[i];
        widget->state.profiles_bonded[i] = state->profiles_bonded[i];
    }

    draw_top(widget->obj, widget->cbuf, &widget->state);
    draw_middle(widget->obj, widget->cbuf2, &widget->state);
}

static void output_status_update_cb(struct output_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_output_status(widget, &state); }
}

static struct output_status_state output_status_get_state(const zmk_event_t *_eh) {
    struct output_status_state state = {
        .selected_endpoint = zmk_endpoints_selected(),
        .active_profile_index = zmk_ble_active_profile_index(),
        .active_profile_connected = zmk_ble_active_profile_is_connected(),
        .active_profile_bonded = !zmk_ble_active_profile_is_open(),
    };
    for (int i = 0; i < MIN(NICEVIEW_PROFILE_COUNT, ZMK_BLE_PROFILE_COUNT); ++i) {
        state.profiles_connected[i] = zmk_ble_profile_is_connected(i);
        state.profiles_bonded[i] = !zmk_ble_profile_is_open(i);
    }
    return state;
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_output_status, struct output_status_state,
                            output_status_update_cb, output_status_get_state)
ZMK_SUBSCRIPTION(widget_output_status, zmk_endpoint_changed);

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_output_status, zmk_usb_conn_state_changed);
#endif
#if defined(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(widget_output_status, zmk_ble_active_profile_changed);
#endif

static void set_layer_status(struct zmk_widget_status *widget, struct layer_status_state state) {
    widget->state.layer_index = state.index;
    widget->state.layer_label = state.label;

    draw_bottom(widget->obj, widget->cbuf3, &widget->state);
}

static void layer_status_update_cb(struct layer_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_layer_status(widget, state); }
}

static struct layer_status_state layer_status_get_state(const zmk_event_t *eh) {
    zmk_keymap_layer_index_t index = zmk_keymap_highest_layer_active();
    return (struct layer_status_state){
        .index = index, .label = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(index))};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_layer_status, struct layer_status_state, layer_status_update_cb,
                            layer_status_get_state)

ZMK_SUBSCRIPTION(widget_layer_status, zmk_layer_state_changed);

static void set_wpm_status(struct zmk_widget_status *widget, struct wpm_status_state state) {
    for (int i = 0; i < 9; i++) {
        widget->state.wpm[i] = widget->state.wpm[i + 1];
    }
    widget->state.wpm[9] = state.wpm;

    draw_top(widget->obj, widget->cbuf, &widget->state);
    draw_middle(widget->obj, widget->cbuf2, &widget->state);
}

static void wpm_status_update_cb(struct wpm_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_wpm_status(widget, state); }
}

struct wpm_status_state wpm_status_get_state(const zmk_event_t *eh) {
    return (struct wpm_status_state){.wpm = zmk_wpm_get_state()};
};

ZMK_DISPLAY_WIDGET_LISTENER(widget_wpm_status, struct wpm_status_state, wpm_status_update_cb,
                            wpm_status_get_state)
ZMK_SUBSCRIPTION(widget_wpm_status, zmk_wpm_state_changed);

int zmk_widget_status_init(struct zmk_widget_status *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_set_size(widget->obj, 160, 68);
    lv_obj_t *top = lv_canvas_create(widget->obj);
    lv_obj_align(top, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_canvas_set_buffer(top, widget->cbuf, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);
    lv_obj_t *middle = lv_canvas_create(widget->obj);
    lv_obj_align(middle, LV_ALIGN_TOP_LEFT, 24, 0);
    lv_canvas_set_buffer(middle, widget->cbuf2, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);
    lv_obj_t *bottom = lv_canvas_create(widget->obj);
    lv_obj_align(bottom, LV_ALIGN_TOP_LEFT, -44, 0);
    lv_canvas_set_buffer(bottom, widget->cbuf3, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);

    sys_slist_append(&widgets, &widget->node);
    widget_battery_status_init();
    widget_output_status_init();
    widget_layer_status_init();
    widget_wpm_status_init();

    return 0;
}

lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget) { return widget->obj; }
