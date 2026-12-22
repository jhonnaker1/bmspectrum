#
# fuse.mk - the Fuse and libspectrum sources BMSpectrum builds.
#
# Included by the kernel's Makefile and by the PC simulator's
# (tools/hostsim/Makefile), which set FUSE, LIBSPECTRUM, ZLIB and FUSE_GEN
# (where tools/gen_fuse.sh puts the generated files). The lists are what Fuse
# 1.10.2's configure chose with the null user interface (make
# print-legacy-engine-inputs), with BMSpectrum's own user interface, sound
# output and timer in place of Fuse's (src/port).
#
# This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
# Raspberry Pi. See LICENSE for licensing details.
#

LIBSPECTRUM_SRCS := \
	bzip2.c buffer.c creator.c crypto.c csw.c csw_write.c dck.c file.c \
	filesystem.c ide.c libspectrum.c memory.c microdrive.c mmc.c plusd.c \
	pzx.c pzx_read.c pzx_write.c pzx_write_plan.c pzx_write_playback.c \
	pzx_write_validate.c rzx.c sna.c ezx.c snp.c dsnap.c snapshot.c \
	symbol_table.c szx.c tap.c tap_pzx.c tape.c tape_block.c tape_text.c \
	timings.c tzx_read.c tzx_write.c tzx_pzx.c utilities.c warajevo_read.c \
	z80.c z80em.c zxs.c wav.c wav_pcm.c wav_write.c zip.c zlib.c \
	myglib/garray.c myglib/ghash.c myglib/gslist.c myglib/glock.c

# zlib 1.4 (third_party/zlib), for libspectrum: inflating and deflating
# only, without its gz* file functions.
ZLIB_SRCS := adler32.c compress.c crc32.c deflate.c infback.c inffast.c inflate.c \
	inftrees.c trees.c uncompr.c zutil.c

# Made by tools/gen_fuse.sh, in $(FUSE_GEN)/libspectrum. sp.c is
# libspectrum's, corrected (see gen_fuse.sh).
LIBSPECTRUM_GEN_SRCS := snap_accessors.c tape_accessors.c tape_set.c sp.c

FUSE_SRCS := \
	display.c display_border.c display_dirty.c display_render.c event.c \
	fuse.c fuse-config.c fuse-filesystem.c fuse-host.c fuse-operations.c \
	input.c input_refresh.c keyboard.c keyboard_refresh.c loader.c \
	loader_detector.c machine.c memory_pages.c mempool.c movie.c module.c \
	periph.c phantom_typist.c profile.c psg.c rectangle.c rzx.c \
	rzx_recording.c screenshot.c slt.c snapshot.c sound.c spectrum.c svg.c \
	tape.c tape_block.c tape_record.c tape_traps.c uidisplay.c utils.c \
	utils_string.c \
	unittests/loader.c unittests/tape.c unittests/helpers.c \
	unittests/floatingbus.c \
	debugger/breakpoint.c debugger/command.c debugger/debugger.c \
	debugger/disassemble.c debugger/event.c debugger/expression.c \
	debugger/system_variable.c debugger/variable.c \
	infrastructure/startup_manager.c infrastructure/startup_files.c \
	machines/machines_periph.c machines/pentagon.c machines/pentagon512.c \
	machines/pentagon1024.c machines/scorpion.c machines/spec128.c \
	machines/spec16.c machines/spec48.c machines/spec48_ntsc.c \
	machines/specplus2.c machines/spec_se.c machines/specplus2a.c \
	machines/specplus3.c machines/specplus3e.c machines/tc2048.c \
	machines/tc2068.c machines/ts2068.c \
	peripherals/dck.c peripherals/if1.c peripherals/if2.c \
	peripherals/joystick.c peripherals/kempmouse.c peripherals/multiface.c \
	peripherals/printer.c peripherals/scld.c peripherals/speccyboot.c \
	peripherals/spectranet.c peripherals/ula.c peripherals/usource.c \
	peripherals/ttx2000s.c \
	peripherals/sound/ay.c peripherals/sound/covox.c \
	peripherals/sound/fuller.c peripherals/sound/melodik.c \
	peripherals/sound/sp0256.c peripherals/sound/specdrum.c \
	peripherals/sound/uspeech.c \
	peripherals/disk/beta.c peripherals/disk/crc.c peripherals/disk/didaktik.c \
	peripherals/disk/disciple.c peripherals/disk/disk.c peripherals/disk/drive.c \
	peripherals/disk/fdd.c peripherals/disk/opus.c peripherals/disk/plusd.c \
	peripherals/disk/trdos.c peripherals/disk/upd_fdc.c peripherals/disk/wd_fdc.c \
	peripherals/ide/divide.c peripherals/ide/divmmc.c peripherals/ide/divxxx.c \
	peripherals/ide/ide.c peripherals/ide/media.c peripherals/ide/nemoide.c peripherals/ide/simpleide.c \
	peripherals/ide/zxatasp.c peripherals/ide/zxcf.c peripherals/ide/zxmmc.c \
	peripherals/ide/xxxmmc.c \
	pokefinder/pokefinder.c pokefinder/pokemem.c \
	sound/ay_engine.c sound/blipbuffer.c sound/dc_filter.c \
	sound/output_mixer.c sound/source_synths.c sound/speaker_filter.c \
	sound/tv_filter.c sound/ula_filter.c \
	timer/timer.c timer/native.c \
	z80/z80.c z80/z80_debugger_variables.c z80/z80_ops.c \
	ui.c menu.c uimedia.c ui/no_widget.c

# Fuse's file and timer services for Unix: the simulator's. The Pi has its
# own (src/port).
FUSE_COMPAT_UNIX_SRCS := \
	compat/unix/dir.c compat/unix/osname.c compat/unix/relative_paths.c \
	compat/unix/paths.c compat/unix/timer.c compat/unix/monotonic.c

# Made by tools/gen_fuse.sh, in $(FUSE_GEN)/fuse.
FUSE_GEN_SRCS := settings.c ui/null/options.c debugger/commandy.c debugger/commandl.c

# Fuse's picture scalers (ui/scaler/) are left out: src/port/noscaler.c.

# Include folders, in this order: the generated files first, then the
# sources. Fuse and libspectrum each have their own config.h.
LIBSPECTRUM_INCLUDES = -I $(FUSE_GEN)/libspectrum -I $(BMSPECTRUM_PORT)/config/libspectrum \
                       -I $(LIBSPECTRUM) -I $(LIBSPECTRUM)/myglib -I $(ZLIB)
FUSE_INCLUDES = -I $(FUSE_GEN)/fuse -I $(BMSPECTRUM_PORT)/config/fuse -I $(FUSE) \
                -I $(FUSE_GEN)/libspectrum

# What gen_fuse.sh reads: a change of these (a new Fuse) makes them again.
FUSE_GEN_INPUTS := $(wildcard $(LIBSPECTRUM)/*.txt $(LIBSPECTRUM)/*.pl $(LIBSPECTRUM)/*.in \
	$(LIBSPECTRUM)/sp.c $(LIBSPECTRUM)/make-perl.c $(FUSE)/*.dat $(FUSE)/*.pl \
	$(FUSE)/perl/* $(FUSE)/ui/options.dat $(FUSE)/ui/null/*.pl $(FUSE)/z80/*.dat \
	$(FUSE)/z80/*.pl $(FUSE)/debugger/command?.[yl] $(FUSE)/ui/widget/fuse.font.sbf)
