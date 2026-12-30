#!/bin/bash
# Boots a throwaway copy of the disk on an emulated early-64-bit CPU with no
# SSE4/AVX, 1 core/2 threads, 1 GB RAM and 1024x600: roughly an Atom N455.
# Software emulation is needed here: KVM would let newer instructions through.
V="${VMDIR:-$HOME/.local/share/customubuntu/vm}"
[ -n "$KEEP" ] || cp --sparse=always "$V/disk.img" "$V/netbook.img"
exec qemu-system-x86_64 -machine q35 -accel tcg,thread=multi -cpu Conroe \
	-smp 2,cores=1,threads=2 -m "${MEM:-1G}" -no-reboot \
	-drive "file=$V/netbook.img,format=raw,if=virtio,cache=unsafe" \
	-device virtio-vga,xres=1024,yres=600 -device virtio-keyboard-pci \
	-device virtio-tablet-pci -kernel "$V/vmlinuz" -display none \
	-serial "file:$V/netbook.log" -monitor "unix:$V/mon-netbook,server,nowait" \
	-append "root=/dev/vda rw console=ttyS0 console=tty0 quiet"
