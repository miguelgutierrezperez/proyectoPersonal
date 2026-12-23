EE_BIN = KATEMIGUE.ELF
EE_OBJS = src/main.o
EE_CFLAGS = -O2 -Wall -Wno-unused-variable -I$(PS2DEV)/gsKit/include -I$(PS2SDK)/ports/include
EE_LDFLAGS = -L$(PS2DEV)/gsKit/lib -L$(PS2SDK)/ports/lib
EE_LIBS = -lgskit_toolkit -lgskit -ldmakit -lpad -laudsrv -lpatches -lpng -lz -lm -lc

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN)$(EE_OBJS)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
