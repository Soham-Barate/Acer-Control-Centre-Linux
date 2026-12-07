/* SPDX-License-Identifier: GPL-2.0 */
#ifndef ALG_FAN_PROTOCOL_H
#define ALG_FAN_PROTOCOL_H

#define ALG_WMBB_GUID_STR	"ABBC0F6D-8EA1-11D1-00A0-C90629100000"

/* Read-only GCMD / CC20 queries verified in AL15G-52 BIOS 1.07.01RAC7 DSDT */
#define ALG_WMI_CMD_PK0C		0x0C
#define ALG_WMI_CMD_FAN1_INFO		0x63
#define ALG_WMI_CMD_FAN2_INFO		0x64
#define ALG_WMI_CMD_FAN3_INFO		0x6E
#define ALG_WMI_CMD_GET_FAN12_RPM	0x70

/* Write SCMD fan commands (ONLY usable when explicitly unlocked + watchdog active) */
#define ALG_WMI_CMD_SET_FAN_DUTY	0x68
#define ALG_WMI_CMD_SET_FAN_AUTO	0x69

/* Battery FlexiCharger (BSCP / BTCP / BAEE) commands verified in AL15G-52 DSDT */
#define ALG_WMI_CMD_SET_FLEXICHARGER	0x76
#define ALG_WMI_CMD_GET_FLEXICHARGER	0x77
#define ALG_FLEXI_SUBCMD_ENABLE		0x05
#define ALG_FLEXI_SUBCMD_THRESH		0x06

#define ALG_FLEXI_MIN_START		10U
#define ALG_FLEXI_MAX_START		95U
#define ALG_FLEXI_MIN_STOP		20U
#define ALG_FLEXI_MAX_STOP		100U
#define ALG_FLEXI_DEFAULT_START		40U
#define ALG_FLEXI_DEFAULT_STOP		80U

/* Clevo IT5570/IT8587 tachometer timer conversion constant */
#define ALG_FAN_CLEVO_TACH_NUM		2156220U
#define ALG_FAN_MIN_SAFE_PWM		64U	/* ~25% floor: never allow 0-stall */
#define ALG_FAN_MAX_PWM			255U
#define ALG_FAN_WATCHDOG_SECS		15U

#endif /* ALG_FAN_PROTOCOL_H */
