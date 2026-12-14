// SPDX-License-Identifier: GPL-2.0-only
#ifndef _LK_PANEL_TD4322_1080P_CMD_H_
#define _LK_PANEL_TD4322_1080P_CMD_H_

/* Panel timings, DCS and autorefresh from the RAPTOR DTB and original aboot. */
static struct panel_config td4322_panel = {
	.panel_node_id = "qcom,mdss_dsi_td4322_1080p_cmd",
	.panel_controller = "dsi:0:",
	.panel_compatible = "qcom,mdss-dsi-panel",
	.panel_interface = 11,
	.panel_type = 1, /* GCDB command mode */
	.panel_destination = "DISPLAY_1",
	.panel_framerate = 60,
};

static struct panel_resolution td4322_resolution = {
	.panel_width = 1080,
	.panel_height = 1920,
	.hfront_porch = 96,
	.hback_porch = 48,
	.hpulse_width = 4,
	.vfront_porch = 3,
	.vback_porch = 5,
	.vpulse_width = 1,
};

static struct color_info td4322_color = {
	.color_format = 24,
	.color_order = DSI_RGB_SWAP_RGB,
	.underflow_color = 0xff,
};

static char td4322_tear_on[] = { 0x35, 0x00, 0x15, 0x80 };
static char td4322_sleep_out[] = { 0x11, 0x00, 0x05, 0x80 };
static char td4322_display_on[] = { 0x29, 0x00, 0x05, 0x80 };
static char td4322_display_off[] = { 0x28, 0x00, 0x05, 0x80 };
static char td4322_sleep_in[] = { 0x10, 0x00, 0x05, 0x80 };

static struct mipi_dsi_cmd td4322_on_commands[] = {
	{ sizeof(td4322_tear_on), td4322_tear_on, 0 },
	{ sizeof(td4322_sleep_out), td4322_sleep_out, 120 },
	{ sizeof(td4322_display_on), td4322_display_on, 20 },
};

static struct mipi_dsi_cmd td4322_off_commands[] = {
	{ sizeof(td4322_display_off), td4322_display_off, 20 },
	{ sizeof(td4322_sleep_in), td4322_sleep_in, 120 },
};

static struct command_state td4322_command_state = {
	.oncommand_state = 0,
	.offcommand_state = 1,
};

static struct commandpanel_info td4322_command_mode = {
	.techeck_enable = 1,
	.tepin_select = 1,
	.teusing_tepin = 1,
	.autorefresh_enable = 1,
	.autorefresh_framenumdiv = 1,
	.tevsync_rdptr_irqline = 44,
	.tedcs_command = 1,
};

static struct videopanel_info td4322_video_params = {
	.hsync_pulse = 1,
	.bllp_eof_power_mode = 1,
	.bllp_power_mode = 1,
	.traffic_mode = 2,
	.bllp_eof_power = 0x9,
};

static struct lane_configuration td4322_lanes = {
	.dsi_lanes = 4,
	.lane0_state = 1,
	.lane1_state = 1,
	.lane2_state = 1,
	.lane3_state = 1,
};

static struct panel_timing td4322_timing = {
	.dsi_dma_trigger = 4,
	.tclk_post = 0x0d,
	.tclk_pre = 0x2e,
};

static const uint32_t td4322_phy_timing[] = {
	0x23, 0x1f, 0x07, 0x09, 0x05, 0x03, 0x04, 0xa0,
	0x23, 0x1f, 0x07, 0x09, 0x05, 0x03, 0x04, 0xa0,
	0x23, 0x1f, 0x07, 0x09, 0x05, 0x03, 0x04, 0xa0,
	0x23, 0x1f, 0x07, 0x09, 0x05, 0x03, 0x04, 0xa0,
	0x23, 0x19, 0x08, 0x08, 0x05, 0x03, 0x04, 0xa0,
};

static struct panel_reset_sequence td4322_reset = {
	.pin_state = { 1, 0, 1 },
	.sleep = { 20, 2, 20 },
	.pin_direction = 2,
};

static struct backlight td4322_backlight = {
	.bl_interface_type = BL_WLED,
	.bl_min_level = 1,
	.bl_max_level = 4095,
};

static struct labibb_desc td4322_bias = {
	.force_config = 1,
	.lab_min_volt = 6000000,
	.lab_max_volt = 6000000,
	.ibb_min_volt = 6000000,
	.ibb_max_volt = 6000000,
	/* The two-bit delay selector maps to 1, 2, 4 and 8 ms on PMI8994. */
	.pwr_up_delay = 3,
	.pwr_down_delay = 3,
	.ibb_discharge_en = 1,
};

static inline void panel_td4322_1080p_cmd_select(struct panel_struct *panel,
					       struct msm_panel_info *pinfo,
					       struct mdss_dsi_phy_ctrl *phy_db)
{
	panel->paneldata = &td4322_panel;
	panel->panelres = &td4322_resolution;
	panel->color = &td4322_color;
	panel->videopanel = &td4322_video_params;
	panel->commandpanel = &td4322_command_mode;
	panel->state = &td4322_command_state;
	panel->laneconfig = &td4322_lanes;
	panel->paneltiminginfo = &td4322_timing;
	panel->panelresetseq = &td4322_reset;
	panel->backlightinfo = &td4322_backlight;
	pinfo->mipi.panel_on_cmds = td4322_on_commands;
	pinfo->mipi.panel_off_cmds = td4322_off_commands;
	pinfo->mipi.num_of_panel_on_cmds = ARRAY_SIZE(td4322_on_commands);
	pinfo->mipi.num_of_panel_off_cmds = ARRAY_SIZE(td4322_off_commands);
	pinfo->labibb = &td4322_bias;
	memcpy(phy_db->timing, td4322_phy_timing, sizeof(td4322_phy_timing));
	phy_db->regulator_mode = DSI_PHY_REGULATOR_DCDC_MODE;
	phy_db->pll_type = DSI_PLL_TYPE_THULIUM;
}

#endif
