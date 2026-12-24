#!/system/bin/sh
# Go 10.3: replaces TrebleDroid's rw-system.sh (docs/port-go103/02, I6-I8). No remount, no resize, no resetprop,
# no block device is opened. Everything here lives in tmpfs, bind mounts and properties, and is gone after a restart.
setprop sys.usb.ffs.aio_compat true
setprop persist.adb.nonblocking_ffs false

mkdir -p /mnt/phh
mount -t tmpfs -o rw,nodev,relatime,mode=755,gid=0 none /mnt/phh
touch /mnt/phh/empty
mkdir /mnt/phh/empty_dir
# /vendor/etc/audio holds one stub policy that would win over the real /vendor/etc/audio_policy_configuration.xml
chcon u:object_r:vendor_configs_file:s0 /mnt/phh/empty_dir
mount -o bind /mnt/phh/empty_dir /vendor/etc/audio

[ -e /dev/block/bootdevice ] || ln -s "/dev/block/platform/$(getprop ro.boot.boot_devices)" /dev/block/bootdevice
[ -d /mnt/vendor/persist ] && mount -o bind /mnt/vendor/persist /persist
setprop sys.usb.all_controllers "$(ls /sys/class/udc | tr ' ' ',')"
# the vendor's composer reads its own properties
setprop debug.phh.props.omposer-service vendor
setprop vendor.display.res_switch_en 1
exit 0
