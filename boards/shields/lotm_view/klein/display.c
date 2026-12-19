// BLE callbacks only publish state. LVGL owns every image change.
#include <zephyr/kernel.h>
#include <zephyr/random/random.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);
#include <drivers/behavior.h>
#include <zmk/battery.h>
#include <zmk/split/bluetooth/peripheral.h>
#include "display.h"
#include "player.h"
#include <string.h>

LV_IMG_DECLARE(lotm_art);
static atomic_t status_word, received_at, valid;
static int receive(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event ev) {
    if (binding->param2 == K_MAGIC) {
        atomic_set(&status_word, binding->param1);
        atomic_set(&received_at, k_uptime_get_32());
        atomic_set(&valid, 1);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}
static const struct behavior_driver_api rx_api = {.binding_pressed = receive};
BEHAVIOR_DT_DEFINE(DT_NODELABEL(klein_rx), NULL, NULL, NULL, NULL,
                   POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &rx_api);

static struct player player;
static lv_obj_t *art;
static uint8_t pixels[8 + sizeof(frames[0])] __aligned(4) = {
    0,0,0,255, 255,255,255,255
};
static const lv_img_dsc_t sprite = {
    .header.cf = LV_IMG_CF_INDEXED_1BIT, .header.w = 140, .header.h = 68,
    .data_size = sizeof(pixels), .data = pixels,
};
static void update(lv_timer_t *timer) {
    uint32_t now = k_uptime_get_32();
    bool linked = zmk_split_bt_peripheral_is_connected() && atomic_get(&valid) &&
        now - (uint32_t)atomic_get(&received_at) < 3 * K_HEARTBEAT_MS;
    uint32_t word = atomic_get(&status_word);
    uint8_t level = zmk_battery_state_of_charge();
    bool low = level <= K_LOW_PERCENT;
    unsigned roll = 0;
    if (player.booted && player.first_idle &&
        (player.scene < TOILET || player.scene > TAIL ||
         (int32_t)(now - player.due) >= 0) &&
        linked && (word & (K_HOST | K_TYPING | K_ASLEEP | K_EMBLEM | 15)) == K_HOST) {
        roll = sys_rand32_get();
    }
    int id = play(&player, now, word, linked, low, roll);
    if (id == -2) {
        lv_img_set_src(art, &lotm_art);
    } else if (id >= 0) {
        lv_img_cache_invalidate_src(&sprite);
        memcpy(pixels + 8, frames[id], sizeof(frames[0]));
        lv_img_set_src(art, &sprite);
        lv_obj_invalidate(art);
    }
    if (timer) {
        unsigned period = player.scene == KL_EMBLEM || low ? 250 : 100;
        if (player.scene == KL_WAKE || player.scene == PARTY) period = 50;
        if (player.scene != KL_EMBLEM) period = MIN(period, player.due - now);
        lv_timer_set_period(timer, MAX(period, 1u));
    }
}
void klein_start(lv_obj_t *image) {
    art = image;
    update(NULL);
    lv_timer_create(update, 50, NULL);
}
