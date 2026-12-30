#!/bin/bash
# Boots a flash image as a USB stick, the way a real PC would.
#   try-flash.sh <image> bios|uefi|secure   (WINDOW=1 to see it)
# Changes stay in the image; use a copy.
img="$1"; how="$2"; name="${NAME:-flash-$how}"; d="$(dirname "$img")"
args=(-machine q35,smm=on -accel kvm -cpu host -smp 2 -m "${MEM:-1G}")
O=/usr/share/OVMF
case "$how" in
bios) ;;
uefi) code=$O/OVMF_CODE_4M.fd vars=$O/OVMF_VARS_4M.fd ;;
secure) code=$O/OVMF_CODE_4M.secboot.fd vars=$O/OVMF_VARS_4M.ms.fd
	args+=(-global driver=cfi.pflash01,property=secure,value=on) ;;
*) echo "usage: $0 <image> bios|uefi|secure"; exit 1 ;;
esac
if [ -n "$code" ]; then
	cp "$vars" "$d/$name.vars"
	args+=(-drive "if=pflash,format=raw,readonly=on,file=$code"
		-drive "if=pflash,format=raw,file=$d/$name.vars")
fi
show=(-display none); [ -z "$WINDOW" ] || show=(-display sdl)
exec qemu-system-x86_64 "${args[@]}" "${show[@]}" -name "$name" \
	-drive "file=$img,format=raw,if=none,id=stick,cache=unsafe" \
	-device qemu-xhci -device usb-storage,drive=stick,bootindex=1 \
	-device usb-kbd -device usb-tablet -vga std -nic user,model=e1000e \
	-serial "file:$d/$name.log" -monitor "unix:$d/mon-$name,server,nowait"
