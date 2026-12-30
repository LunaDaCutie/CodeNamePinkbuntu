#!/bin/bash
# Boots a throwaway copy of the disk on an emulated Intel Atom N455 netbook:
# 1 core/2 threads, no SSE4/AVX, 1024x600.   netbook.sh [window|hidden]
# MEM=2G, VM= (disk copy name), KEEP=1 (use the copy again), CPU= (Conroe...),
# VGA= (std, cirrus...) and EXTRA= (kernel options) try other old PCs.
# FLASH=1 starts pinkbuntu.img the way a real netbook would, boot loader and all.
# Software emulation is needed here: KVM would let newer instructions through.
# It is slow by itself, and cannot copy an Atom's or DDR2's exact speed.
V="${VMDIR:-$HOME/.local/share/customubuntu/vm}"
disk="$V/${VM:-netbook}.img"; from=disk.img; [ -z "$FLASH" ] || from=pinkbuntu.img
[ -n "$KEEP" ] || { cp --sparse=always "$V/$from" "$disk"; [ -z "$FLASH" ] || truncate -s 8G "$disk"; }
start=(-drive "file=$disk,format=raw,if=virtio,cache=unsafe" -kernel "$V/vmlinuz"
	-append "root=/dev/vda rw console=ttyS0 console=tty0 quiet $EXTRA")
[ -z "$FLASH" ] || start=(-drive "file=$disk,format=raw,if=none,id=d,cache=unsafe" -device ide-hd,drive=d)
atom="Conroe,family=6,model=28,stepping=10,+movbe,+cx16,model-id=Intel(R) Atom(TM) CPU N455 @ 1.66GHz"
vga=(-device virtio-vga,xres=1024,yres=600); [ -z "$VGA" ] || vga=(-vga "$VGA")
show=(-display none); [ "$1" != window ] || show=(-display sdl -name "Pinkbuntu on an Atom N455")
exec qemu-system-x86_64 -machine q35 -accel tcg,thread=multi -cpu "${CPU:-$atom}" \
	-smp 2,cores=1,threads=2 -m "${MEM:-1G}" -no-reboot \
	"${vga[@]}" "${show[@]}" -device virtio-keyboard-pci \
	-device virtio-tablet-pci "${start[@]}" \
	-serial "file:$V/${VM:-netbook}.log" -monitor "unix:$V/mon-${VM:-netbook},server,nowait"
