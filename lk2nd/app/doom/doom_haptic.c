/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Direct PMI8994 LRA haptic SFX + pitch-modulated MUS feedback for DoomGeneric.
 */

#include <debug.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "doomgeneric.h"
#include "i_sound.h"
#include "w_wad.h"
#include "z_zone.h"

extern void pmic_spmi_reg_mask_write(uint32_t addr, uint8_t mask, uint8_t val);

/* Referenced by i_sound.c when FEATURE_SOUND is enabled */
int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

/* PMI8994 haptic peripheral at slave_id 3, base 0xC000 -> 0x3C000 */
#define HAP_BASE          0x3C000U
#define HAP_EN_CTL_REG    (HAP_BASE + 0x46U)
#define HAP_EN_CTL2_REG   (HAP_BASE + 0x48U)
#define HAP_ACT_TYPE_REG  (HAP_BASE + 0x4CU)
#define HAP_WAV_SHAPE_REG (HAP_BASE + 0x4DU)
#define HAP_PLAY_MODE_REG (HAP_BASE + 0x4EU)
#define HAP_LRA_AUTO_REG  (HAP_BASE + 0x4FU)
#define HAP_VMAX_REG      (HAP_BASE + 0x51U)
#define HAP_ILIM_REG      (HAP_BASE + 0x52U)
#define HAP_SC_DEB_REG    (HAP_BASE + 0x53U)
#define HAP_RATE_CFG1_REG (HAP_BASE + 0x54U)
#define HAP_RATE_CFG2_REG (HAP_BASE + 0x55U)
#define HAP_INT_PWM_REG   (HAP_BASE + 0x56U)
#define HAP_PWM_CAP_REG   (HAP_BASE + 0x58U)
#define HAP_BRAKE_REG     (HAP_BASE + 0x5CU)
#define HAP_PLAY_REG      (HAP_BASE + 0x70U)

#define HAP_RATE_190HZ    0x041CU /* 5263 us / 5 us */

static bool hap_inited;
static bool vib_active;
static uint32_t vib_off_ms;
static int vib_prio;
static uint8_t cur_vmax = 0x22;
static uint16_t cur_rate = HAP_RATE_190HZ;

static void haptic_hw_init(void)
{
	if (hap_inited)
		return;

	pmic_spmi_reg_mask_write(HAP_ACT_TYPE_REG,  0x01, 0x00); /* LRA */
	pmic_spmi_reg_mask_write(HAP_LRA_AUTO_REG,  0x70, 0x00); /* auto-res off */
	pmic_spmi_reg_mask_write(HAP_PLAY_MODE_REG, 0x3F, 0x00); /* direct */
	pmic_spmi_reg_mask_write(HAP_VMAX_REG,      0x3F, cur_vmax);
	pmic_spmi_reg_mask_write(HAP_ILIM_REG,      0x01, 0x01); /* 800mA */
	pmic_spmi_reg_mask_write(HAP_SC_DEB_REG,    0x07, 0x01); /* 8 clk */
	pmic_spmi_reg_mask_write(HAP_INT_PWM_REG,   0x03, 0x01); /* 505kHz */
	pmic_spmi_reg_mask_write(HAP_PWM_CAP_REG,   0x03, 0x01); /* 13pF */
	pmic_spmi_reg_mask_write(HAP_WAV_SHAPE_REG, 0x01, 0x01); /* square */
	pmic_spmi_reg_mask_write(HAP_RATE_CFG1_REG, 0xFF, cur_rate & 0xFF);
	pmic_spmi_reg_mask_write(HAP_RATE_CFG2_REG, 0x0F, (cur_rate >> 8) & 0x0F);
	pmic_spmi_reg_mask_write(HAP_EN_CTL2_REG,   0x01, 0x01); /* brake en */
	pmic_spmi_reg_mask_write(HAP_BRAKE_REG,     0xFF, 0x0F);
	hap_inited = true;
}

static void haptic_pulse_ex(uint32_t duration_ms, int prio, uint8_t vmax, uint16_t rate_cfg)
{
	uint32_t now = DG_GetTicksMs();

	if (vib_active && prio < vib_prio)
		return;

	haptic_hw_init();

	if (vmax != cur_vmax) {
		pmic_spmi_reg_mask_write(HAP_VMAX_REG, 0x3F, vmax);
		cur_vmax = vmax;
	}
	if (rate_cfg != cur_rate) {
		pmic_spmi_reg_mask_write(HAP_RATE_CFG1_REG, 0xFF, rate_cfg & 0xFF);
		pmic_spmi_reg_mask_write(HAP_RATE_CFG2_REG, 0x0F, (rate_cfg >> 8) & 0x0F);
		cur_rate = rate_cfg;
	}

	if (!vib_active) {
		pmic_spmi_reg_mask_write(HAP_EN_CTL_REG, 0x80, 0x80);
		pmic_spmi_reg_mask_write(HAP_PLAY_REG,   0x80, 0x80);
		vib_active = true;
	}
	vib_off_ms = now + duration_ms;
	vib_prio = prio;
}

void doom_haptic_poll(void)
{
	if (vib_active && (int32_t)(DG_GetTicksMs() - vib_off_ms) >= 0) {
		pmic_spmi_reg_mask_write(HAP_EN_CTL_REG, 0x80, 0x00);
		pmic_spmi_reg_mask_write(HAP_PLAY_REG,   0x80, 0x00);
		vib_active = false;
		vib_prio = 0;
	}
}

void doom_haptic_stop(void)
{
	if (vib_active) {
		pmic_spmi_reg_mask_write(HAP_EN_CTL_REG, 0x80, 0x00);
		pmic_spmi_reg_mask_write(HAP_PLAY_REG,   0x80, 0x00);
		vib_active = false;
		vib_prio = 0;
	}
}

/* --- SFX Module --- */

static snddevice_t sfx_devices[] = {
	SNDDEVICE_SB,
};

static boolean use_sfx_prefix_flag;
static uint32_t ch_end_ms[16];

static boolean haptic_sfx_init(boolean use_sfx_prefix)
{
	use_sfx_prefix_flag = use_sfx_prefix;
	memset(ch_end_ms, 0, sizeof(ch_end_ms));
	haptic_hw_init();
	return true;
}

static void haptic_sfx_shutdown(void)
{
	doom_haptic_stop();
}

static int haptic_get_sfx_lumpnum(sfxinfo_t *sfx)
{
	char namebuf[16];

	if (sfx->link)
		sfx = sfx->link;

	if (use_sfx_prefix_flag)
		snprintf(namebuf, sizeof(namebuf), "ds%s", sfx->name);
	else
		snprintf(namebuf, sizeof(namebuf), "%s", sfx->name);

	return W_CheckNumForName(namebuf);
}

static void haptic_sfx_update(void)
{
	doom_haptic_poll();
}

static void haptic_sfx_update_params(int channel, int vol, int sep)
{
	(void)channel;
	(void)vol;
	(void)sep;
}

static bool str_has(const char *hay, const char *needle)
{
	return hay && strstr(hay, needle) != NULL;
}

static int haptic_sfx_start(sfxinfo_t *sfx, int channel, int vol, int sep)
{
	const char *n;
	uint32_t dur = 25;
	uint8_t vmax = 0x22;
	uint16_t rate = HAP_RATE_190HZ;
	int prio = 2;

	(void)sep;

	if (!sfx || channel < 0 || channel >= 16)
		return -1;

	n = sfx->name;
	if (vol <= 0)
		return channel;

	if (str_has(n, "rxplod") || str_has(n, "barexp") ||
	    str_has(n, "rlaunc") || str_has(n, "bfg") ||
	    str_has(n, "pldeth") || str_has(n, "dshtgn")) {
		dur = 140;
		vmax = 0x3F;
		rate = HAP_RATE_190HZ;
		prio = 4;
	} else if (str_has(n, "shotgn") || str_has(n, "pistol") ||
		   str_has(n, "plasma") || str_has(n, "plpain") ||
		   str_has(n, "saw") || str_has(n, "pain") ||
		   str_has(n, "dth") || str_has(n, "posit") ||
		   str_has(n, "bg") || str_has(n, "sg") ||
		   str_has(n, "dm") || str_has(n, "cyb") ||
		   str_has(n, "spid")) {
		dur = 75;
		vmax = 0x3F;
		rate = HAP_RATE_190HZ;
		prio = 3;
	} else {
		dur = 35;
		vmax = 0x34;
	}

	haptic_pulse_ex(dur, prio, vmax, rate);
	ch_end_ms[channel] = DG_GetTicksMs() + dur;
	return channel;
}

static void haptic_sfx_stop(int channel)
{
	if (channel >= 0 && channel < 16)
		ch_end_ms[channel] = 0;
}

static boolean haptic_sfx_is_playing(int channel)
{
	if (channel < 0 || channel < 16) {
		if (channel < 0)
			return false;
		return (int32_t)(ch_end_ms[channel] - DG_GetTicksMs()) > 0;
	}
	return false;
}

static void haptic_sfx_cache(sfxinfo_t *sounds, int num_sounds)
{
	(void)sounds;
	(void)num_sounds;
}

sound_module_t DG_sound_module = {
	sfx_devices,
	arrlen(sfx_devices),
	haptic_sfx_init,
	haptic_sfx_shutdown,
	haptic_get_sfx_lumpnum,
	haptic_sfx_update,
	haptic_sfx_update_params,
	haptic_sfx_start,
	haptic_sfx_stop,
	haptic_sfx_is_playing,
	haptic_sfx_cache,
};

/* --- MUS Music Pitch-Modulated Beat Module --- */

struct mus_song {
	const uint8_t *score;
	uint32_t score_len;
};

static snddevice_t music_devices[] = {
	SNDDEVICE_SB,
};

static struct mus_song *cur_song;
static uint32_t song_pos;
static bool song_playing;
static bool song_paused;
static bool song_looping;
static uint32_t next_mus_tick_ms;
static uint32_t last_beat_ms;
static int active_mus_ch = -1;
static uint8_t active_mus_note;

/* Rate CFG = 200000 / freq_hz kept tight in LRA sweet spot (165..208 Hz) */
static const uint16_t midi_oct_rates[12] = {
	1212, /* 165 Hz */
	1183, /* 169 Hz */
	1156, /* 173 Hz */
	1130, /* 177 Hz */
	1105, /* 181 Hz */
	1081, /* 185 Hz */
	1058, /* 189 Hz */
	1036, /* 193 Hz */
	1015, /* 197 Hz */
	 995, /* 201 Hz */
	 976, /* 205 Hz */
	 961, /* 208 Hz */
};

static uint16_t midi_note_to_rate(uint8_t note)
{
	/* Map E1M1 main riff range (40..52) cleanly around LRA resonance (170..208 Hz) */
	if (note <= 41)
		return 1176; /* ~170 Hz low chug */
	if (note >= 45 && note <= 55) {
		static const uint16_t riff_rates[11] = {
			1143, /* 45: 175 Hz */
			1111, /* 46: 180 Hz */
			1081, /* 47: 185 Hz */
			1053, /* 48: 190 Hz */
			1026, /* 49: 195 Hz */
			1000, /* 50: 200 Hz */
			 976, /* 51: 205 Hz */
			 961, /* 52: 208 Hz */
			 952, /* 53: 210 Hz */
			 943, /* 54: 212 Hz */
			 935, /* 55: 214 Hz */
		};
		return riff_rates[note - 45];
	}
	int idx = ((int)note + 3) % 12;
	return midi_oct_rates[idx];
}

static boolean haptic_music_init(void)
{
	haptic_hw_init();
	return true;
}

static void haptic_music_shutdown(void)
{
	song_playing = false;
	doom_haptic_stop();
}

static void haptic_music_set_vol(int volume)
{
	(void)volume;
}

static void haptic_music_pause(void)
{
	song_paused = true;
}

static void haptic_music_resume(void)
{
	song_paused = false;
	next_mus_tick_ms = DG_GetTicksMs();
}

static void *haptic_music_register(void *data, int len)
{
	const uint8_t *p = (const uint8_t *)data;
	uint16_t score_len, score_start;
	struct mus_song *song;

	if (!p || len < 16 || memcmp(p, "MUS\x1a", 4) != 0)
		return NULL;

	memcpy(&score_len, p + 4, 2);
	memcpy(&score_start, p + 6, 2);
	if ((int)score_start + (int)score_len > len || score_len == 0)
		return NULL;

	song = Z_Malloc(sizeof(*song), PU_STATIC, NULL);
	song->score = p + score_start;
	song->score_len = score_len;
	return song;
}

static void haptic_music_unregister(void *handle)
{
	if (handle == cur_song) {
		song_playing = false;
		cur_song = NULL;
	}
	if (handle)
		Z_Free(handle);
}

static void haptic_music_play(void *handle, boolean looping)
{
	cur_song = (struct mus_song *)handle;
	if (!cur_song)
		return;

	song_pos = 0;
	song_looping = looping;
	song_paused = false;
	song_playing = true;
	next_mus_tick_ms = DG_GetTicksMs();
	last_beat_ms = 0;
}

static void haptic_music_stop(void)
{
	song_playing = false;
}

static boolean haptic_music_is_playing(void)
{
	return song_playing;
}

static void haptic_music_poll(void)
{
	uint32_t now = DG_GetTicksMs();
	int guard = 0;

	doom_haptic_poll();

	if (!song_playing || song_paused || !cur_song)
		return;

	if ((int32_t)(now - next_mus_tick_ms) < 0)
		return;

	if ((int32_t)(now - next_mus_tick_ms) > 250)
		next_mus_tick_ms = now;

	while (song_playing && (int32_t)(now - next_mus_tick_ms) >= 0 && guard++ < 64) {
		uint8_t ev, type, ch, last;
		uint32_t delay = 0;

		if (song_pos >= cur_song->score_len) {
			if (song_looping) {
				song_pos = 0;
			} else {
				song_playing = false;
				break;
			}
		}

		ev = cur_song->score[song_pos++];
		type = (ev >> 4) & 0x7;
		ch = ev & 0xf;
		last = ev & 0x80;

		switch (type) {
		case 0: /* Release note */
			if (song_pos < cur_song->score_len) {
				uint8_t rnote = cur_song->score[song_pos++] & 0x7F;
				if ((int)ch == active_mus_ch && rnote == active_mus_note &&
				    vib_active && vib_prio <= 2) {
					vib_off_ms = now;
					active_mus_ch = -1;
				}
			}
			break;
		case 1: /* Play note */
			if (song_pos < cur_song->score_len) {
				uint8_t note = cur_song->score[song_pos++];
				uint8_t n = note & 0x7F;
				if ((note & 0x80) && song_pos < cur_song->score_len)
					song_pos++;
				if (ch == 1 && (now - last_beat_ms >= 10)) {
					bool accent = (n >= 45);
					haptic_pulse_ex(750, 2,
							accent ? 0x3F : 0x26,
							midi_note_to_rate(n));
					active_mus_ch = 1;
					active_mus_note = n;
					last_beat_ms = now;
				} else if ((ch == 0 || ch == 15) && !vib_active &&
					   (now - last_beat_ms >= 40)) {
					haptic_pulse_ex(18, 1, 0x22,
							ch == 15 ? HAP_RATE_190HZ : midi_note_to_rate(n));
					active_mus_ch = (int)ch;
					active_mus_note = n;
					last_beat_ms = now;
				}
			}
			break;
		case 2:
		case 3:
			if (song_pos < cur_song->score_len) song_pos++;
			break;
		case 4:
			if (song_pos + 1 < cur_song->score_len) song_pos += 2;
			else song_pos = cur_song->score_len;
			break;
		case 6:
			if (song_looping)
				song_pos = 0;
			else
				song_playing = false;
			last = 0;
			break;
		default:
			break;
		}

		if (last && song_playing) {
			uint8_t b;
			do {
				if (song_pos >= cur_song->score_len)
					break;
				b = cur_song->score[song_pos++];
				delay = (delay << 7) | (b & 0x7f);
			} while (b & 0x80);
			next_mus_tick_ms += (delay * 1000U) / 140U;
		}
	}
}

music_module_t DG_music_module = {
	music_devices,
	arrlen(music_devices),
	haptic_music_init,
	haptic_music_shutdown,
	haptic_music_set_vol,
	haptic_music_pause,
	haptic_music_resume,
	haptic_music_register,
	haptic_music_unregister,
	haptic_music_play,
	haptic_music_stop,
	haptic_music_is_playing,
	haptic_music_poll,
};
