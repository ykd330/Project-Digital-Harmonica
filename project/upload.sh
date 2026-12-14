#! /bin/sh
sudo mknod /dev/mykey c 120 12
sudo mknod /dev/mybuzzer c 120 8
sudo mknod /dev/myhcsr04 c 120 4
sudo mknod /dev/devtest c 120 0

sudo rmmod devtest
sudo rmmod buzz
sudo rmmod key
sudo rmmod hcs

sudo insmod devtest.ko
sudo insmod buzz.ko
sudo insmod key.ko
sudo insmod hcs.ko

dtc -@ -I dts -O dtb -o my-buzzer.dtbo my-buzzer-overlay.dts
dtc -@ -I dts -O dtb -o my-hcsr04.dtbo my-hcsr04-overlay.dts
dtc -@ -I dts -O dtb -o my-pdev.dtbo my-pdev-overlay.dts

sudo dtoverlay -d . my-pdev
sudo dtoverlay -d . my-buzzer
sudo dtoverlay -d . my-hcsr04