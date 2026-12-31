#!/bin/sh
# Runs once as init from a copy of the finished system: puts it on the flash
# image (/dev/vdb) with build.sh's boot files (/dev/vdc), so that the image
# starts on BIOS and UEFI PCs by itself.
export PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LANG=C.UTF-8
mount -t proc proc /proc; mount -t sysfs sys /sys; mount -t tmpfs tmpfs /run
mount -o remount,rw /
work() {
	set -e
	t=/run/target
	mkdir -p $t /run/src /run/boot
	mount -o ro /dev/vdc /run/boot
	mkfs.ext4 -q -L pinx /dev/vdb2
	mount /dev/vdb2 $t
	mount --bind / /run/src # only the disk, without /proc and the like
	cp -a /run/src/. $t/
	rm -f $t/flash-setup.sh
	uuid="$(blkid -s UUID -o value /dev/vdb2)"
	echo "UUID=$uuid / ext4 noatime,errors=remount-ro 0 1" >$t/etc/fstab
	# Every PC gets its own; a flashed image must not carry one around.
	: >$t/etc/machine-id
	ln -sf /etc/machine-id $t/var/lib/dbus/machine-id
	rm -f $t/var/lib/systemd/random-seed
	ln -sf /usr/share/zoneinfo/Etc/UTC $t/etc/localtime; rm -f $t/etc/timezone
	mkdir -p $t/var/lib/pinx; : >$t/var/lib/pinx/need-grow
	for d in dev proc sys run; do mount --rbind /$d $t/$d; done
	chroot $t update-initramfs -c -k all
	# BIOS and CSM
	chroot $t grub-install --target=i386-pc --boot-directory=/boot /dev/vdb
	mkdir -p /dev/disk/by-uuid # what udev would do; update-grub looks here
	ln -sf ../../vdb2 "/dev/disk/by-uuid/$uuid"
	chroot $t update-grub
	grep -q "root=UUID=$uuid" $t/boot/grub/grub.cfg
	! grep -q /dev/vd $t/boot/grub/grub.cfg
	# UEFI: Ubuntu's signed loaders, so Secure Boot can stay on.
	mkfs.vfat -F 32 -s 1 -n PINKBOOT /dev/vdb1
	e=/run/esp/EFI
	mkdir -p /run/esp
	mount /dev/vdb1 /run/esp
	mkdir -p $e/BOOT $e/ubuntu
	cp /run/boot/BOOTX64.EFI /run/boot/grubx64.efi /run/boot/mmx64.efi $e/BOOT/
	printf 'search.fs_uuid %s root\nset prefix=($root)/boot/grub\nconfigfile $prefix/grub.cfg\n' \
		"$uuid" >$e/ubuntu/grub.cfg
	cp $e/ubuntu/grub.cfg $e/BOOT/grub.cfg
	# A few 64-bit Atoms have a 32-bit UEFI; that one has no signed loader.
	# It reads the grub.cfg next to it.
	grub-mkimage -d /run/boot/i386-efi -O i386-efi -p /EFI/BOOT \
		-o $e/BOOT/BOOTIA32.EFI \
		part_msdos part_gpt fat ext2 search search_fs_uuid search_label \
		configfile normal linux all_video efi_gop gfxterm font gzio echo test \
		true loadenv sleep reboot halt boot regexp gettext png minicmd ls cat probe
	ls -l $t/boot/ $e/BOOT
	df -m $t /run/esp
	umount /run/esp /run/boot
	for d in dev proc sys run; do umount -l $t/$d; done
	umount $t
}
work & # not "work &&", which would turn set -e off inside it
if wait $!; then echo "FLASH: OK"; else echo "FLASH: FAILED"; fi
sync; echo b >/proc/sysrq-trigger; sleep 9
