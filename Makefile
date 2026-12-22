#---------------------------------------------------------------------------------
# NEON ALLEY RUMBLE - Nintendo DS homebrew beat-'em-up
# Build with devkitARM (devkitPro). Run: make
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/ds_rules

TARGET   := beatemup
BUILD    := build
SOURCES  := source
INCLUDES :=

ARCH     := -march=armv5te -mtune=arm946e-s -mthumb

CFLAGS   := -g -Wall -O2 -ffunction-sections -fdata-sections $(ARCH) $(INCLUDE) -DARM9
LDFLAGS  := -specs=ds_arm9.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map) -Wl,--gc-sections

LIBS     := -lnds9
LIBDIRS  := $(LIBNDS)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT    := $(CURDIR)/$(TARGET)
export VPATH     := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR   := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
# sfx_data.c and music_data.c are generated at build time; list an object explicitly
# when its source file does not exist yet.
GEN_OBJ  := $(if $(wildcard $(CURDIR)/source/music_data.c),,music_data.o) \
            $(if $(wildcard $(CURDIR)/source/sfx_data.c),,sfx_data.o)
export OFILES := $(CFILES:.c=.o) $(GEN_OBJ)
export LD     := $(CC)
export INCLUDE := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                  $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                  -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean

$(BUILD): source/sfx_data.c source/music_data.c
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

# Sound effects and music are generated from tools/*.py (needs python3).
source/sfx_data.c: tools/gen_sfx.py
	@echo generating sound effects ...
	@python3 tools/gen_sfx.py

source/music_data.c: tools/gen_music.py
	@echo generating music ...
	@python3 tools/gen_music.py

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds $(TARGET).ds.gba

else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).nds : $(OUTPUT).elf
$(OUTPUT).elf : $(OFILES)

-include $(DEPENDS)

endif
