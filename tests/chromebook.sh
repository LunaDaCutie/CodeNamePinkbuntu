#!/bin/bash
# Which PCs count as Chromebooks, and whether keyd knows every key in their maps.
#   tests/chromebook.sh <keyd program>
cd "$(dirname "$0")/.."; T="$(mktemp -d)" || exit 1; bad=0; KEYD="${1:-keyd.rvaiya}"
pc() { # bios, maker, model, acpi device, top row
	P="$(mktemp -d "$T/pcXXXX")"
	export DMI="$P/dmi" ACPI="$P/acpi" SERIO="$P/serio" CHOICE="$P/choice" OUT="$P/map.conf"
	mkdir -p "$DMI" "$ACPI" "$SERIO/serio0"
	echo "$1" >"$DMI/bios_vendor"; echo "$2" >"$DMI/sys_vendor"; echo "$3" >"$DMI/product_name"
	[ -z "$4" ] || mkdir "$ACPI/$4"
	[ -z "$5" ] || echo "$5" >"$SERIO/serio0/function_row_physmap"
}
is() {
	got="$(config/bin/pinx-chromebook check)"
	if [ "$got" = "$1" ]; then echo "ok: $2 -> $got"; else echo "BAD: $2 -> $got"; bad=1; fi
}
map() {
	config/bin/pinx-chromebook
	# Every name must be one keyd knows, with modifiers such as C- taken off.
	odd="$(sed -n '/^\[main\]/,$p' "$OUT" | grep ' = ' | sed 's/ = /\n/; s/\n[CA]-/\n/; s/\n[CA]-/\n/' \
		| sort -u | grep -vxFf <("$KEYD" list-keys))"
	[ -z "$odd" ] && echo "  all names known" || { echo "BAD: unknown names:" $odd; bad=1; }
	for l in "$@"; do
		grep -qxF -- "$l" "$OUT" && echo "  $l" || { echo "BAD: no $l"; bad=1; }
	done
}
pc coreboot GOOGLE Peppy; is yes "old Chromebook"; map "f1 = back" "f10 = volumeup" "f8 = f8"
pc coreboot Google Eve; is yes Pixelbook; map "f7 = playpause"
pc coreboot Acer Kasumi GOOG0004:00 "EA E7 91 92 93 94 95 A0 AE B0"; is yes "new Chromebook"; map "back = f1" "f5 = sysrq" "volumeup = f10"
pc coreboot Google X "" "EA E7 96 92"; is yes "unknown top key"; map "scale = f4"
pc coreboot HP Barla; echo MrChromebox-2512.0 >"$DMI/bios_version"; is yes "MrChromebox, other maker"; map "f1 = back"
pc coreboot System76 "Lemur Pro"; is no "System76 laptop"
pc "INSYDE Corp." Framework "Laptop 13" GOOG0004:00; is no "Framework laptop"
pc Google Google "Google Compute Engine"; is no "Google's cloud"
pc "American Megatrends Inc." ASUS 1015PEM; is no netbook
echo on >"$CHOICE"; is yes "netbook, set by hand"
pc coreboot GOOGLE Peppy; echo off >"$CHOICE"; is no "Chromebook, turned off"
rm -rf "${T:?}"
[ $bad = 0 ] && echo "chromebook: all ok"
