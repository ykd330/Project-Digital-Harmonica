obj-m := buzz.o
obj-m += devtest.o
obj-m += hcs.o
obj-m += key.o



KERNELDIR := /lib/modules/$(shell uname -r)/build
DEFCOMFILELIST := myapp.c songs.c harm.c file.c
PWD := $(shell pwd)
CC := aarch64-linux-gnu-gcc

default:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules
	$(CC) -Wall -Wextra -pthread -o myapp $(DEFCOMFILELIST)

clean:
	rm -f *.o *.ko *.mod *.mod.c modules.order Module.symvers
	rm -f .*.*.cmd .*.*.*.cmd
	rm -rf .tmp_versions
	rm -f apptest
