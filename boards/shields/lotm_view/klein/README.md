# Klein for Sofle-J

Built for the lotm_view shield at dfb87c2 and ZMK v0.3.0. On the chirakey-live-keys branch it runs on ZMK for Zephyr 4.1 and LVGL 9; use the files from that branch's build for both halves. The central sends status using the existing split behavior characteristic. No computer app is required. The peripheral renders 58 distinct frames with 83 timed entries. All 15 clips share a single 1,232-byte indexed LVGL image buffer. The top battery canvas and the left dashboard are unchanged.

## Install and check

1. Use the Build ZMK firmware run for the klein-companion branch. Keep your working lotm-customization firmware for rollback.
2. Extract the firmware artifact. Flash the eyelash_sofle_right image to the right half and the eyelash_sofle_studio_left image to the left half using the same bootloader procedure as before. Do not flash settings_reset. Both halves need the new build for synchronization.
3. Check wake, battery header and the first idle (Toilet Klein). The right side may briefly show the waiting scene until it receives status. Type on each side, then exceed 65 WPM. Try plugging the left side into a USB host, disconnecting the host, and reconnecting. USB celebration uses HID enumeration, not charging alone.
4. Hold both layer thumb keys (layers 1 and 2) together for two seconds. Release both and repeat to return. The mode resets when the central reboots. This leaves all bindings intact.
5. Layers 1 through 4 select Leonard, Amon, Audrey and The Fool while active. Layer art takes priority over typing. The stock map only has momentary keys for 1 and 2. Use Studio to assign access to 3 and 4 if desired.
6. After roughly 60 seconds without keycode or layer activity, the connected cat sleeps. At 15% battery or below on the right, non-startup and non-USB frames last at least 1.5 seconds. Existing deep sleep settings still apply.

## Maintenance

Adjust config.h for timing and idle selection weights (sum to 100). The renderer uses the shield's native 140 by 68 orientation. Each row is 18 bytes, MSB first, with four unused bits. Set bits are black. The BLE command is sent to slot zero, at most once per 400 ms during steady typing and every five seconds while idle, plus state changes. The display goes to waiting after three missed heartbeats or split disconnection. ZMK v0.3.0's peripheral handler can log an unhandled command after invoking a behavior due to switch fallthrough.

Run the standalone checks from this directory with a desktop C compiler.

    cc -std=c11 -Wall -Wextra -Werror test_player.c -o /tmp/klein-test && /tmp/klein-test

These checks exercise the player, not Zephyr, physical display polarity, sleep current or the BLE link. To roll back, flash both previous working images.
