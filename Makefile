EE_BIN = KATEMIGUE.ELF
EE_OBJS = src/main.o usbd_irx.o bdm_irx.o bdmfs_fatfs_irx.o usbmass_bd_irx.o audsrv_irx.o
EE_CFLAGS = -O2 -Wall -Wno-unused-variable
EE_INCS = -I$(GSKIT)/include -I$(PS2SDK)/ports/include
EE_LDFLAGS = -L$(GSKIT)/lib -L$(PS2SDK)/ports/lib
EE_LIBS = -lgskit_toolkit -lgskit -ldmakit -lpng -lz -laudsrv -lpatches -lpad

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS) usbd_irx.c bdm_irx.c bdmfs_fatfs_irx.c usbmass_bd_irx.c audsrv_irx.c

audsrv_irx.c:
	bin2c $(PS2SDK)/iop/irx/audsrv.irx $@ audsrv_irx

usbd_irx.c:
	bin2c $(PS2SDK)/iop/irx/usbd.irx $@ usbd_irx

bdm_irx.c:
	bin2c $(PS2SDK)/iop/irx/bdm.irx $@ bdm_irx

bdmfs_fatfs_irx.c:
	bin2c $(PS2SDK)/iop/irx/bdmfs_fatfs.irx $@ bdmfs_fatfs_irx

usbmass_bd_irx.c:
	bin2c $(PS2SDK)/iop/irx/usbmass_bd.irx $@ usbmass_bd_irx

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
