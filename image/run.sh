#!/bin/bash
# Boots the disk in QEMU.   run.sh [window|setup|hidden]
V="${VMDIR:-$HOME/.local/share/customubuntu/vm}"
mode="${1:-window}"
if [ -w /dev/kvm ]; then accel=(-accel kvm -cpu host)
else accel=(-accel tcg,thread=multi -cpu max); fi
# The setup boot can be redone, so it may skip waiting for the real disk.
cache=writeback; [ "$mode" = setup ] && cache=unsafe
args=(-machine q35 "${accel[@]}" -smp 6 -m 3G -no-reboot
	-drive "file=${DISK:-$V/disk.img},format=raw,if=virtio,cache=$cache"
	-device virtio-vga,xres=1280,yres=800 -device virtio-keyboard-pci
	-device virtio-tablet-pci -nic user,model=virtio-net-pci
	-kernel "$V/vmlinuz")
cmd="root=/dev/vda rw console=ttyS0 console=tty0 quiet"
case "$mode" in
setup) exec qemu-system-x86_64 "${args[@]}" -display none -serial stdio -monitor none \
	-append "root=/dev/vda rw console=ttyS0 init=/first-boot.sh" ;;
update) exec qemu-system-x86_64 "${args[@]}" -display none -serial stdio -monitor none \
	-drive "file=$V/payload.img,format=raw,if=virtio" \
	-append "root=/dev/vda rw console=ttyS0 init=/pinx-update" ;;
hidden) exec qemu-system-x86_64 "${args[@]}" -display none -serial "file:$V/serial.log" \
	-monitor "unix:$V/mon,server,nowait" -qmp "unix:$V/qmp,server,nowait" -append "$cmd" ;;
*) exec qemu-system-x86_64 "${args[@]}" -display sdl -name "Pinx desktop" \
	-serial "file:$V/serial.log" -monitor "unix:$V/mon,server,nowait" -qmp "unix:$V/qmp,server,nowait" -append "$cmd" ;;
esac
