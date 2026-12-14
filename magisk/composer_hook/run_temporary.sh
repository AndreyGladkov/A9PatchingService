# Run as: su --mount-master -c 'sh run_temporary.sh <tag>' with composer-service.regional-hook and
# libReadingModeEngine.so in /data/local/tmp. Undone by a reboot.
set -eu
TAG=$1
V=/vendor/bin/hw/vendor.qti.hardware.display.composer-service
L=/vendor/lib64/libReadingModeEngine.so
T=/mnt/a9nt
mkdir -p $T
mountpoint -q $T || mount -t tmpfs -o mode=755 tmpfs $T
cp /data/local/tmp/composer-service.regional-hook $T/composer-$TAG
cp /data/local/tmp/libReadingModeEngine.so $T/libReadingModeEngine-$TAG.so
chmod 755 $T/composer-$TAG; chown root:shell $T/composer-$TAG
chmod 644 $T/libReadingModeEngine-$TAG.so; chown root:root $T/libReadingModeEngine-$TAG.so
chcon u:object_r:hal_graphics_composer_default_exec:s0 $T/composer-$TAG
chcon u:object_r:vendor_file:s0 $T/libReadingModeEngine-$TAG.so
mount -o bind $T/composer-$TAG $V
mount -o bind $T/libReadingModeEngine-$TAG.so $L
sha256sum $V $L
setprop ctl.restart vendor.qti.hardware.display.composer
