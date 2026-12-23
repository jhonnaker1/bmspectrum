#
# Makefile for the BMSpectrum kernel image.
#
# Run ./make_all.sh once first; it builds circle-stdlib and then this.
# After that "make" rebuilds the kernel image for the board circle-stdlib is
# built for: kernel7.img (Pi 2), kernel8-32.img (Pi 3), kernel8-rpi4.img
# (Pi 4, 64-bit) or kernel_2712.img (Pi 5, 64-bit).
# ./build_sdcard.sh stages everything for the SD card in build/sdcard.
#

ROOT := $(CURDIR)

ifeq ($(wildcard third_party/circle-stdlib/Config.mk),)
$(error circle-stdlib is not configured. Run ./make_all.sh first)
endif

include third_party/circle-stdlib/Config.mk
# RASPPI (the board) is in Circle's own Config.mk, which circle-stdlib's
# configure writes and Circle's Rules.mk reads; it's needed here first to
# pick the board's display and sound code.
include $(CIRCLEHOME)/Config.mk

BMSPECTRUM_VERSION ?= $(shell tools/version.sh --semver)
BMSPECTRUM_GIT ?= $(shell tools/version.sh --git)

# Fuse, libspectrum and zlib (unmodified submodules), and the files
# tools/gen_fuse.sh makes from them. The source lists are in
# src/port/fuse.mk, shared with the PC simulator (tools/hostsim).
FUSE := third_party/fuse
LIBSPECTRUM := third_party/libspectrum
ZLIB := third_party/zlib
BMSPECTRUM_PORT := src/port
BUILD := build
FUSE_GEN := $(BUILD)/fuse-gen
FUSE_VERSION := $(shell sed -n 's/^\#define VERSION "\(.*\)"/\1/p' src/port/config/fuse/config.h)

include src/port/fuse.mk

FUSE_OBJS := $(addprefix $(BUILD)/zlib/,$(ZLIB_SRCS:.c=.o)) \
             $(addprefix $(BUILD)/libspectrum/,$(LIBSPECTRUM_SRCS:.c=.o)) \
             $(addprefix $(BUILD)/libspectrum-gen/,$(LIBSPECTRUM_GEN_SRCS:.c=.o)) \
             $(addprefix $(BUILD)/fuse/,$(FUSE_SRCS:.c=.o)) \
             $(addprefix $(BUILD)/fuse-gen/obj/,$(FUSE_GEN_SRCS:.c=.o))
FUSE_LIB := $(BUILD)/libfuse.a

OBJS = src/main.o src/kernel.o src/logging.o src/options.o src/settings.o \
       src/profiles/profile_boot.o src/profiles/profile_kv.o src/profiles/profile_store.o \
       src/port/menu_profiles.o src/port/profile_summary.o \
       src/port/platform.o src/port/bmspectrum_ui.o src/port/fusecfg.o \
       src/port/keymap.o src/port/joystick.o src/port/menu.o src/port/osd.o \
       src/port/unzip.o src/port/disks.o src/port/tapes.o src/port/snapshots.o src/port/hdmimode.o \
       src/port/peripherals.o src/port/drives.o src/port/diskio.o src/port/screen_capture.o \
       src/port/screen_capture_name.o src/port/web_requests.o src/port/noscaler.o src/port/compat.o src/port/posix_extra.o src/port/fswrap.o \
       src/network.o src/network_time_sync.o \
       src/webui/webui.o src/webui/webui_http.o src/webui/webui_fs.o \
       src/webui/webui_machine.o src/webui/webui_media.o src/webui/webui_profiles.o src/webui/webui_assets.o \
       src/sdcard/sd_fs_fatfs.o src/sdcard/sd_fs_file.o \
       src/kms/common/modes.o

# Display and sound. The Pi 2 and 3 use the VideoCore through VCHIQ
# (dispmanx, from BMC64); the Pi 4 and 5 use Circle's framebuffer and HDMI
# sound drivers (src/av/, shared by both; see docs/PI4.md and docs/PI5.md).
ifneq ($(filter 4 5,$(RASPPI)),)
OBJS += src/av/video.o src/av/sound.o src/av/hdmisound.o src/av/scaler.o \
        src/kms/common/filter.o \
        src/v3d/gpu.o src/v3d/draw.o src/v3d/crt.o \
        src/v3d/shaders.o
# The direct display driver: the Pi 4's (src/kms/pi4/) or the Pi 5's
# (src/kms/pi5/), with shared filter kernels and mode calculations.
ifeq ($(RASPPI),4)
OBJS += src/kms/pi4/dlist.o src/kms/pi4/hvs.o src/kms/pi4/display.o \
        src/kms/pi4/phy.o src/kms/pi4/modeset.o
else
OBJS += src/kms/pi5/dlist.o src/kms/pi5/hvs.o src/kms/pi5/display.o \
        src/kms/pi5/phy.o src/kms/pi5/modeset.o \
        src/pi45/board.o src/pi45/fan.o
endif
# Smooth scaling and the CRT shader are drawn by the ARM: -O3 lets GCC turn
# their per-pixel loops into NEON code (tools/pi4scaler tests the same).
src/av/scaler.o: OPTIMIZE = -O3
else
OBJS += src/fbl.o src/crt_pi_idx.o src/crt_pi_rgb.o src/vchiqsound.o \
        src/vchiqsoundbasedevice.o
endif

include $(CIRCLEHOME)/Rules.mk

INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) -I $(CIRCLEHOME)/addon/fatfs

# See src/port/fswrap.c
LDFLAGS += --wrap=stat

VERSION_DEFINES = -DBMSPECTRUM_VERSION=\"$(BMSPECTRUM_VERSION)\" \
                  -DBMSPECTRUM_GIT=\"$(BMSPECTRUM_GIT)\" -DFUSE_VERSION=\"$(FUSE_VERSION)\"
CFLAGS += $(VERSION_DEFINES)
CPPFLAGS += $(VERSION_DEFINES)

# The generated files (libspectrum.h, Fuse's settings and options, the
# menu font...), made with the Mac's or PC's own compiler and Perl.
GEN_STAMP := $(FUSE_GEN)/.stamp
$(GEN_STAMP): tools/gen_fuse.sh src/port/config/libspectrum/config.h $(FUSE_GEN_INPUTS)
	@echo "  GEN   $(FUSE_GEN)"
	@CC= CFLAGS= tools/gen_fuse.sh $(FUSE_GEN)
	@touch $@

# circle-stdlib's Config.mk puts libstdc++'s headers first, for C too, and
# its stdatomic.h is C++ only: C files get GCC's own, through this folder.
C_INCLUDE := $(BUILD)/c-include
$(C_INCLUDE)/stdatomic.h: third_party/circle-stdlib/Config.mk
	@mkdir -p $(dir $@)
	@echo '#include "$(subst ",,$(STDDEF_INCPATH))/stdatomic.h"' > $@
$(GEN_STAMP): $(C_INCLUDE)/stdatomic.h

# The port's C files include Fuse's headers; Fuse and libspectrum each
# have their own config.h (src/port/config).
C_FIXES := -I $(C_INCLUDE) -include src/port/config/circle_c.h
src/port/%.o src/port/%.d: CFLAGS += $(C_FIXES) $(FUSE_INCLUDES) -I src/port -std=gnu11
src/port/screen_capture.o src/port/screen_capture.d: CFLAGS += -I $(ZLIB)
$(OBJS): $(GEN_STAMP)
$(FUSE_OBJS) $(filter src/port/%.o,$(OBJS)): src/port/config/circle_c.h
# Their dependency files too, which make writes first: made before the
# generated headers exist, they would name them as missing files.
$(patsubst %.o,%.d,$(filter src/port/%.o,$(OBJS))): $(GEN_STAMP)

# Fuse, libspectrum and zlib: compiled into build/ so the submodules stay
# clean, their warnings left to their authors.
THIRD_PARTY_CFLAGS = $(C_FIXES) -std=gnu11 -w

$(BUILD)/zlib/%.o: $(ZLIB)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(THIRD_PARTY_CFLAGS) -c -o $@ $<

$(BUILD)/libspectrum/%.o: $(LIBSPECTRUM)/%.c $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(THIRD_PARTY_CFLAGS) $(LIBSPECTRUM_INCLUDES) -c -o $@ $<

$(BUILD)/libspectrum-gen/%.o: $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC    $(FUSE_GEN)/libspectrum/$*.c"
	@$(CC) $(CFLAGS) $(THIRD_PARTY_CFLAGS) $(LIBSPECTRUM_INCLUDES) -c -o $@ $(FUSE_GEN)/libspectrum/$*.c

$(BUILD)/fuse/%.o: $(FUSE)/%.c $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(THIRD_PARTY_CFLAGS) $(FUSE_INCLUDES) -c -o $@ $<

$(BUILD)/fuse-gen/obj/%.o: $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC    $(FUSE_GEN)/fuse/$*.c"
	@$(CC) $(CFLAGS) $(THIRD_PARTY_CFLAGS) $(FUSE_INCLUDES) -I $(FUSE)/debugger -c -o $@ $(FUSE_GEN)/fuse/$*.c

$(FUSE_LIB): $(FUSE_OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(FUSE_OBJS)

# The web UI's pages are compiled in. Regenerate them when they change.
WEBUI_ASSETS = $(shell find src/webui/assets -type f)
src/webui/webui_assets.c: $(WEBUI_ASSETS) tools/gen_webui_assets.py
	@echo "  GEN   $@"
	@python3 tools/gen_webui_assets.py

# Fuse's and libspectrum's configure write config.h at their top levels,
# which would be picked up instead of src/port/config's. They must not
# exist in the submodules.
check-submodule:
	@for f in $(FUSE)/config.h $(LIBSPECTRUM)/config.h; do \
		if [ -f $$f ]; then echo "Remove $$f (generated by configure)"; exit 1; fi; \
	done

$(TARGET).img: check-submodule $(FUSE_LIB)

ifneq ($(filter 4 5,$(RASPPI)),)
VIDEOCORE_LIBS :=
else
VIDEOCORE_LIBS := \
	$(CIRCLEHOME)/addon/vc4/vchiq/libvchiq.a \
	$(CIRCLEHOME)/addon/vc4/interface/bcm_host/libbcm_host.a \
	$(CIRCLEHOME)/addon/vc4/interface/khronos/libkhrn_client.a \
	$(CIRCLEHOME)/addon/vc4/interface/vmcs_host/libvmcs_host.a \
	$(CIRCLEHOME)/addon/vc4/interface/vcos/libvcos.a \
	$(CIRCLEHOME)/addon/linux/liblinuxemu.a
endif

LIBS := $(FUSE_LIB) \
	$(CIRCLE_STDLIB_INSTALL_DIR)/lib/libm.a \
	$(CIRCLE_STDLIB_INSTALL_DIR)/lib/libc.a \
	$(CIRCLE_STDLIB_INSTALL_DIR)/lib/libcirclenewlib.a \
	$(CIRCLEHOME)/addon/SDCard/libsdcard.a \
	$(CIRCLEHOME)/lib/usb/libusb.a \
	$(CIRCLEHOME)/lib/input/libinput.a \
	$(CIRCLEHOME)/addon/fatfs/libfatfs.a \
	$(CIRCLEHOME)/lib/fs/libfs.a \
	$(CIRCLEHOME)/lib/net/libnet.a \
	$(CIRCLEHOME)/addon/wlan/hostap/wpa_supplicant/libwpa_supplicant.a \
	$(CIRCLEHOME)/addon/wlan/libwlan.a \
	$(VIDEOCORE_LIBS) \
	$(CIRCLEHOME)/lib/sound/libsound.a \
	$(CIRCLEHOME)/lib/sched/libsched.a \
	$(CIRCLEHOME)/lib/libcircle.a

EXTRACLEAN += $(OBJS) src/*.o src/port/*.d src/*.d src/webui/*.d src/sdcard/*.d src/profiles/*.d \
              src/av/*.o src/av/*.d src/kms/common/*.o src/kms/common/*.d \
              src/kms/pi4/*.o src/kms/pi4/*.d \
              src/kms/pi5/*.o src/kms/pi5/*.d src/v3d/*.o src/v3d/*.d \
              src/pi45/*.o src/pi45/*.d
.PHONY: check-submodule distclean

distclean: clean
	rm -rf $(BUILD)

-include $(DEPS)
