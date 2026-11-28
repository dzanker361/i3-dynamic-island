#!/bin/sh
LED_DIR="/sys/class/leds/spi::kbd_backlight"
echo "$(cat "$LED_DIR/max_brightness")" > "$LED_DIR/brightness"
