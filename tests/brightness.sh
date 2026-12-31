# The brightness keys reach pinx-brightness, and it picks the right steps.
mkdir -p /tmp/bin /tmp/sys/backlight/{raw0,fw0} /tmp/sys/leds/chromeos::kbd_backlight
printf '#!/bin/sh\necho "$1" >>/tmp/asked\n' >/tmp/bin/pinx-brightness; chmod +x /tmp/bin/*
kill $PINX; wait $PINX; PATH="/tmp/bin:$PATH" "$B/${BIN:-pinx}" >>"$OUT/pinx.log" 2>&1 & PINX=$!; sleep 1
key XF86MonBrightnessUp; key XF86MonBrightnessDown; key XF86KbdBrightnessUp; key XF86KbdBrightnessDown; key XF86KbdLightOnOff; sleep .4
echo "asked: $(tr '\n' ' ' </tmp/asked)"; shot 1; alive brightness
printf '#!/bin/sh\necho "$6 $7 $8 $9"\n' >/tmp/bin/busctl; chmod +x /tmp/bin/busctl
lvl() { echo "$2" >"/tmp/sys/$1/max_brightness"; echo "$3" >"/tmp/sys/$1/brightness"; }
b() { SYS=/tmp/sys PATH="/tmp/bin:$PATH" config/bin/pinx-brightness "$@"; }
echo raw >/tmp/sys/backlight/raw0/type; echo firmware >/tmp/sys/backlight/fw0/type; lvl backlight/raw0 5000 10
K=leds/chromeos::kbd_backlight
lvl backlight/fw0 15 8; b up; b down; lvl backlight/fw0 15 1; b down; lvl backlight/fw0 15 15; b up
lvl $K 100 5; b keys-down; b keys-toggle; lvl $K 100 0; b keys-toggle; b keys-up
