# SPDX-License-Identifier: BSD-3-Clause
LOCAL_DIR := $(GET_LOCAL_DIR)

DOOMGENERIC_SRC := $(DOOMGENERIC_DIR)/doomgeneric

DOOM_INCLUDES := \
	-I$(LOCAL_DIR)/compat \
	-I$(DOOMGENERIC_SRC)

DOOM_CFLAGS := \
	-DDOOMGENERIC_RESX=640 \
	-DDOOMGENERIC_RESY=400 \
	-D__DOOM_LK__ \
	-DFEATURE_SOUND \
	-DNORMALUNIX \
	-DLINUX \
	-include $(LOCAL_DIR)/compat/doom_lk_compat.h \
	-Wno-error \
	-Wno-unused-parameter \
	-Wno-sign-compare \
	-Wno-missing-field-initializers \
	-Wno-pointer-sign \
	-Wno-unused-variable \
	-Wno-unused-but-set-variable \
	-Wno-missing-prototypes \
	-Wno-strict-prototypes \
	-Wno-old-style-definition \
	-Wno-undef

OBJS += \
	$(LOCAL_DIR)/doom_compat.o \
	$(LOCAL_DIR)/doom_haptic.o \
	$(LOCAL_DIR)/doom_lk.o

DOOM_CORE_SRCS := \
	am_map.c d_event.c d_items.c d_iwad.c d_loop.c d_main.c d_mode.c d_net.c \
	doomdef.c doomgeneric.c doomstat.c dstrings.c dummy.c \
	f_finale.c f_wipe.c g_game.c hu_lib.c hu_stuff.c info.c \
	i_cdmus.c i_endoom.c i_input.c i_joystick.c i_scale.c i_sound.c \
	i_system.c i_timer.c i_video.c \
	m_argv.c m_bbox.c m_cheat.c m_config.c m_controls.c m_fixed.c \
	m_menu.c m_misc.c m_random.c memio.c \
	p_ceilng.c p_doors.c p_enemy.c p_floor.c p_inter.c p_lights.c \
	p_map.c p_maputl.c p_mobj.c p_plats.c p_pspr.c p_saveg.c \
	p_setup.c p_sight.c p_spec.c p_switch.c p_telept.c p_tick.c p_user.c \
	r_bsp.c r_data.c r_draw.c r_main.c r_plane.c r_segs.c r_sky.c r_things.c \
	s_sound.c sha1.c sounds.c st_lib.c st_stuff.c statdump.c \
	tables.c v_video.c w_checksum.c w_file.c w_file_stdc.c \
	w_main.c w_wad.c wi_stuff.c z_zone.c

OBJS += $(addprefix $(LOCAL_DIR)/dg/, $(DOOM_CORE_SRCS:.c=.o))

$(BUILDDIR)/$(LOCAL_DIR)/doom_compat.o: $(LOCAL_DIR)/doom_compat.c $(SRCDEPS)
	@$(MKDIR)
	@echo compiling $<
	$(NOECHO)$(CC) $(CFLAGS) $(THUMBCFLAGS) --std=c99 $(DOOM_INCLUDES) $(INCLUDES) -c $< -MD -MT $@ -MF $(@:%o=%d) -o $@

$(BUILDDIR)/$(LOCAL_DIR)/doom_haptic.o: $(LOCAL_DIR)/doom_haptic.c $(SRCDEPS)
	@$(MKDIR)
	@echo compiling $<
	$(NOECHO)$(CC) $(CFLAGS) $(THUMBCFLAGS) --std=c99 $(DOOM_INCLUDES) $(DOOM_CFLAGS) $(INCLUDES) -c $< -MD -MT $@ -MF $(@:%o=%d) -o $@

$(BUILDDIR)/$(LOCAL_DIR)/doom_lk.o: $(LOCAL_DIR)/doom_lk.c $(SRCDEPS)
	@$(MKDIR)
	@echo compiling $<
	$(NOECHO)$(CC) $(CFLAGS) $(THUMBCFLAGS) --std=c99 -I$(DOOMGENERIC_SRC) $(INCLUDES) -c $< -MD -MT $@ -MF $(@:%o=%d) -o $@

$(BUILDDIR)/$(LOCAL_DIR)/dg/%.o: $(DOOMGENERIC_SRC)/%.c $(SRCDEPS)
	@$(MKDIR)
	@echo compiling $<
	$(NOECHO)$(CC) $(CFLAGS) $(THUMBCFLAGS) --std=c99 $(DOOM_INCLUDES) $(DOOM_CFLAGS) $(INCLUDES) -c $< -MD -MT $@ -MF $(@:%o=%d) -o $@
