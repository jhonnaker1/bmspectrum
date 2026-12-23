#
# Builds the PC test harness for the emulator port (see host_sim.c).
#
#   make -C tools/hostsim
#   tools/hostsim/run_tests.sh
#

ROOT := ../..
FUSE := $(ROOT)/third_party/fuse
LIBSPECTRUM := $(ROOT)/third_party/libspectrum
ZLIB := $(ROOT)/third_party/zlib
BMSPECTRUM_PORT := $(ROOT)/src/port
OUT := build
FUSE_GEN := $(OUT)/fuse-gen
include $(ROOT)/src/port/fuse.mk

all: $(OUT)/bmspectrum_sim $(OUT)/diskio_test

CC ?= cc
CXX ?= c++
CFLAGS = -O2 -g -std=gnu11
# Third-party code: built as it is, its warnings left to its authors.
QUIET = -w

# The generated files, made once (and again when the generator changes).
GEN_STAMP := $(FUSE_GEN)/.stamp
$(GEN_STAMP): $(ROOT)/tools/gen_fuse.sh $(ROOT)/src/port/config/libspectrum/config.h $(FUSE_GEN_INPUTS)
	$(ROOT)/tools/gen_fuse.sh $(FUSE_GEN)
	@touch $@

LIBSPECTRUM_OBJS := $(addprefix $(OUT)/libspectrum/,$(LIBSPECTRUM_SRCS:.c=.o)) \
                    $(addprefix $(OUT)/libspectrum-gen/,$(LIBSPECTRUM_GEN_SRCS:.c=.o))
FUSE_OBJS := $(addprefix $(OUT)/fuse/,$(FUSE_SRCS:.c=.o)) \
             $(addprefix $(OUT)/fuse/,$(FUSE_COMPAT_UNIX_SRCS:.c=.o)) \
             $(addprefix $(OUT)/fuse-gen/obj/,$(FUSE_GEN_SRCS:.c=.o))
PORT_OBJS := $(addprefix $(OUT)/port/,platform.o bmspectrum_ui.o fusecfg.o keymap.o \
             joystick.o menu.o osd.o unzip.o disks.o tapes.o snapshots.o hdmimode.o \
             peripherals.o drives.o diskio.o noscaler.o screen_capture.o screen_capture_name.o \
             web_requests.o menu_profiles.o profile_summary.o)
CORE_OBJS := $(addprefix $(OUT)/bmspectrum/,settings.o profiles/profile_boot.o profiles/profile_kv.o \
             profiles/profile_store.o sdcard/sd_fs_file.o) $(OUT)/sd_fs_posix.o
WEBUI_OBJS := $(addprefix $(OUT)/webui/,webui.o webui_fs.o webui_http.o webui_machine.o webui_media.o \
              webui_profiles.o webui_assets.o webui_sim.o)
ZLIB_OBJS := $(addprefix $(OUT)/zlib/,$(ZLIB_SRCS:.c=.o))
OBJS := $(ZLIB_OBJS) $(LIBSPECTRUM_OBJS) $(FUSE_OBJS) $(PORT_OBJS) $(CORE_OBJS) $(WEBUI_OBJS) $(OUT)/host_sim.o $(OUT)/live.o

$(OUT)/bmspectrum_sim: $(OBJS)
	$(CXX) -o $@ $(OBJS) -lm

$(OUT)/libspectrum/%.o: $(LIBSPECTRUM)/%.c $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(QUIET) $(LIBSPECTRUM_INCLUDES) -c -o $@ $<

$(OUT)/zlib/%.o: $(ZLIB)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(QUIET) -c -o $@ $<

$(OUT)/libspectrum-gen/%.o: $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(QUIET) $(LIBSPECTRUM_INCLUDES) -c -o $@ $(FUSE_GEN)/libspectrum/$*.c

$(OUT)/fuse/%.o: $(FUSE)/%.c $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(QUIET) $(FUSE_INCLUDES) -c -o $@ $<

$(OUT)/fuse-gen/obj/%.o: $(GEN_STAMP)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(QUIET) $(FUSE_INCLUDES) -I $(FUSE)/debugger -c -o $@ $(FUSE_GEN)/fuse/$*.c

CORE_HEADERS := $(ROOT)/src/settings.h $(wildcard $(ROOT)/src/profiles/*.h) $(ROOT)/src/sdcard/sd_fs.h

$(OUT)/port/screen_capture.o: CFLAGS += -I $(ZLIB)

$(OUT)/port/%.o: $(ROOT)/src/port/%.c $(ROOT)/src/port/bmspectrum.h $(ROOT)/src/port/bmspectrum_ui.h \
                 $(ROOT)/src/port/fusecfg.h $(ROOT)/src/port/peripherals.h $(ROOT)/src/port/osd.h \
                 $(ROOT)/src/port/web_requests.h $(ROOT)/src/port/profile_summary.h $(ROOT)/src/host.h \
                 $(ROOT)/src/port/diskio.h $(CORE_HEADERS) $(GEN_STAMP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -Wno-unused-parameter $(FUSE_INCLUDES) -I $(BMSPECTRUM_PORT) \
	      -c -o $@ $<

$(OUT)/bmspectrum/%.o: $(ROOT)/src/%.c $(CORE_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -c -o $@ $<

# The card is the directory the simulator runs in.
$(OUT)/sd_fs_posix.o: $(ROOT)/tools/sdcard/sd_fs_posix.c $(ROOT)/src/sdcard/sd_fs.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/host_sim.o: host_sim.c live.h webui_sim.h $(ROOT)/src/settings.h $(ROOT)/src/host.h $(ROOT)/src/port/web_requests.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

# src/port/diskio.c by itself, with libspectrum.
DISKIO_TEST := diskio_test.c $(ROOT)/src/port/diskio.c $(ROOT)/src/port/diskio.h $(ROOT)/src/host.h
$(OUT)/diskio_test: $(DISKIO_TEST) $(LIBSPECTRUM_OBJS) $(ZLIB_OBJS)
	$(CC) $(CFLAGS) -Wall -Wextra -fsanitize=address,undefined $(LIBSPECTRUM_INCLUDES) \
	      -o $@ $< $(LIBSPECTRUM_OBJS) $(ZLIB_OBJS) -lm

$(OUT)/live.o: live.c live.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -Wextra -DLIVE_HTML=\"$(abspath live.html)\" -c -o $@ $<

# The web UI's server, as on the Pi, with circle_sim.h for Circle's headers.
CIRCLE_STAMP := $(OUT)/circle/.stamp
CIRCLE_HEADERS := bcmpropertytags logger machineinfo netdevice string timer types \
                  net/in net/ipaddress net/netsubsystem net/socket sched/scheduler sched/task
$(CIRCLE_STAMP): Makefile
	@mkdir -p $(OUT)/circle/net $(OUT)/circle/sched
	@for h in $(CIRCLE_HEADERS); do echo '#include "circle_sim.h"' > $(OUT)/circle/$$h.h; done
	@touch $@

WEBUI_HEADERS := $(wildcard $(ROOT)/src/webui/*.h) $(ROOT)/src/port/web_requests.h \
                 $(ROOT)/src/port/profile_summary.h $(ROOT)/src/host.h $(CORE_HEADERS) circle_sim.h webui_sim.h
WEBUI_FLAGS = -O2 -g -Wall -I $(OUT) -I . -DBMSPECTRUM_VERSION='"sim"' -DBMSPECTRUM_GIT='"sim"'
$(OUT)/webui/%.o: $(ROOT)/src/webui/%.cpp $(WEBUI_HEADERS) $(CIRCLE_STAMP)
	@mkdir -p $(dir $@)
	$(CXX) $(WEBUI_FLAGS) -std=gnu++17 -c -o $@ $<

$(OUT)/webui/%.o: $(ROOT)/src/webui/%.c $(WEBUI_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Wall -c -o $@ $<

$(OUT)/webui/webui_sim.o: webui_sim.cpp $(WEBUI_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(WEBUI_FLAGS) -std=gnu++17 -c -o $@ $<

clean:
	rm -rf $(OUT)

.PHONY: all clean
