#!/bin/bash
# Boots a throwaway copy of the disk on an emulated early-64-bit CPU with no
# SSE4/AVX, 1 core/2 threads, 1 GB RAM and 1024x600: roughly an Atom N455.
# VM= (disk copy name), CPU=, VGA= (std, cirrus...) and EXTRA= (kernel options) try other old PCs.
# Software emulation is needed here: KVM would let newer instructions through.
V="${VMDIR:-$HOME/.local/share/customubuntu/vm}"
[ -n "$KEEP" ] || cp --sparse=always "$V/disk.img" "$V/${VM:-netbook}.img"
vga="-device virtio-vga,xres=1024,yres=600"; [ -z "$VGA" ] || vga="-vga $VGA"
exec qemu-system-x86_64 -machine q35 -accel tcg,thread=multi -cpu "${CPU:-Conroe}" \
	-smp 2,cores=1,threads=2 -m "${MEM:-1G}" -no-reboot \
	-drive "file=$V/${VM:-netbook}.img,format=raw,if=virtio,cache=unsafe" \
	$vga -device virtio-keyboard-pci \
	-device virtio-tablet-pci -kernel "$V/vmlinuz" -display none \
	-serial "file:$V/${VM:-netbook}.log" -monitor "unix:$V/mon-${VM:-netbook},server,nowait" \
	-append "root=/dev/vda rw console=ttyS0 console=tty0 quiet $EXTRA"
