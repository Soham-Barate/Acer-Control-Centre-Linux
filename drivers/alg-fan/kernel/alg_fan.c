// SPDX-License-Identifier: GPL-2.0
/*
 * alg_fan.c - Acer ALG (AL15G-52 / Insyde BIOS 1.07.01RAC7 / EC 7.3) WMI Fan Driver
 *
 * Protocol verified from live decompiled DSDT AML (\_SB_.WMI.WMBB, GUID
 * ABBC0F6D-8EA1-11D1-00A0-C90629100000):
 *
 *   Read-only GCMD / CC20 queries (safe):
 *     0x70  GetFan12RPM -> ECMD(0xC0, 0x03) | ECMD(0xC0, 0x04)
 *     0x63  Fan1Info    -> ECMD(0xC0, 0x02) | ECMD(0xC0, 0x03)
 *     0x64  Fan2Info    -> ECMD(0xC0, 0x00)
 *     0x0C  PK0C        -> EC.RPM1..3 + 0xC0 snapshot (cross-check)
 *
 *   Write SCMD commands:
 *     0x68  SetFanDuty      -> ECMD(0xC1, 0x01..0x04, duty) (experimental_fan_write=0 default)
 *     0x69  SetFanAutoDuty  -> ECMD(0xC1, 0xFF, 0x01..0x04)
 *     0x76  SetFlexiCharger -> Subcmd 0x06 (BSCP start%, BTCP stop%) + Subcmd 0x05 (BAEE enable -> ECMD 0xCB)
 *     0x77  GetFlexiCharger -> Returns (BTCP << 16) | (BSCP << 8) | (BAEE >> 1)
 *
 * Fan writes remain strictly READ-ONLY (experimental_fan_write=0) by default.
 * FlexiCharger limits (10 <= start < stop <= 100) are strictly bounds-checked in-kernel.
 */

#include <linux/acpi.h>
#include <linux/cleanup.h>
#include <linux/device.h>
#include <linux/dmi.h>
#include <linux/hwmon.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/types.h>
#include <linux/unaligned.h>
#include <linux/wmi.h>
#include <linux/workqueue.h>

#include "../include/protocol.h"
#include "../include/version.h"

/*
 * rpm_mode:
 *   0 = Clevo tachometer timer period formula: rpm = (raw == 0 ? 0 : 2156220 / raw)
 *   1 = Direct raw RPM reported directly by firmware (no division)
 */
static int rpm_mode;
module_param(rpm_mode, int, 0644);
MODULE_PARM_DESC(rpm_mode, "RPM decode mode: 0 = 2156220/raw (Clevo EC default), 1 = direct raw RPM");

/*
 * experimental_fan_write:
 *   Strictly FALSE (0) by default for Priority 1 read-only safety.
 *   Setting 1 enables pwm1/pwm2/pwm1_enable writes guarded by a 25% duty floor
 *   and a 15-second auto-revert watchdog.
 */
static bool experimental_fan_write;
module_param(experimental_fan_write, bool, 0444);
MODULE_PARM_DESC(experimental_fan_write, "Allow experimental SCMD 0x68/0x69 fan writes with safety watchdog (default: 0 / read-only)");

static bool flexicharger_write = true;
module_param(flexicharger_write, bool, 0644);
MODULE_PARM_DESC(flexicharger_write, "Allow DSDT-verified SCMD 0x76 FlexiCharger battery threshold writes on verified AL15G-52 (default: 1)");

static bool force_model;
module_param(force_model, bool, 0444);
MODULE_PARM_DESC(force_model, "Allow read-only probing on unverified Acer/Clevo models (default: 0)");

static bool force_unverified_write;
module_param(force_unverified_write, bool, 0444);
MODULE_PARM_DESC(force_unverified_write, "Allow write commands on unverified Acer ALG BIOS/models (unsafe; default: 0)");

struct alg_fan_priv {
	struct wmi_device *wdev;
	struct device *hwmon_dev;
	struct mutex lock;
	struct delayed_work watchdog_work;

	unsigned long last_refresh_jiffies;
	bool cache_valid;
	u32 raw_cmd70;
	u32 raw_cmd63;
	u32 raw_cmd64;
	u32 raw_cmd77;
	u16 raw_fan1;
	u16 raw_fan2;
	u8 duty1;
	u8 duty2;
	u8 temp1_remote;
	u8 temp1_local;
	u8 temp2_remote;
	u8 temp2_local;

	bool flexi_supported;
	bool flexi_enabled;
	u8 flexi_start;
	u8 flexi_stop;

	bool manual_active[2];
	u8 manual_duty[2];
};

static int alg_fan_wmi_call_u32(struct wmi_device *wdev, u32 method_id,
				u32 arg_val, u32 *ret_val)
{
	__le32 arg_le = cpu_to_le32(arg_val);
	struct acpi_buffer in = {
		.length = sizeof(arg_le),
		.pointer = &arg_le,
	};
	struct acpi_buffer out = { ACPI_ALLOCATE_BUFFER, NULL };
	union acpi_object *obj;
	acpi_status status;
	int ret = 0;

	status = wmidev_evaluate_method(wdev, 0, method_id, &in, &out);
	if (ACPI_FAILURE(status))
		return -EIO;

	obj = out.pointer;
	if (!obj)
		return -ENODATA;

	if (obj->type == ACPI_TYPE_INTEGER) {
		if (ret_val)
			*ret_val = (u32)obj->integer.value;
	} else if (obj->type == ACPI_TYPE_BUFFER && obj->buffer.length >= 4) {
		if (ret_val)
			*ret_val = get_unaligned_le32(obj->buffer.pointer);
	} else {
		ret = -EPROTO;
	}

	kfree(out.pointer);
	return ret;
}

static int alg_fan_wmi_call_buf(struct wmi_device *wdev, u32 method_id,
				u8 *buf_out, size_t max_len, size_t *out_len)
{
	__le32 arg_le = 0;
	struct acpi_buffer in = {
		.length = sizeof(arg_le),
		.pointer = &arg_le,
	};
	struct acpi_buffer out = { ACPI_ALLOCATE_BUFFER, NULL };
	union acpi_object *obj;
	acpi_status status;
	size_t copy_len;

	status = wmidev_evaluate_method(wdev, 0, method_id, &in, &out);
	if (ACPI_FAILURE(status))
		return -EIO;

	obj = out.pointer;
	if (!obj || obj->type != ACPI_TYPE_BUFFER) {
		kfree(out.pointer);
		return -EPROTO;
	}

	copy_len = min_t(size_t, obj->buffer.length, max_len);
	memcpy(buf_out, obj->buffer.pointer, copy_len);
	if (out_len)
		*out_len = copy_len;

	kfree(out.pointer);
	return 0;
}

static unsigned int alg_fan_decode_rpm(u16 raw)
{
	if (raw == 0 || raw == 0xFFFF)
		return 0;

	if (rpm_mode == 1)
		return raw;

	/* Standard Clevo EC tachometer period counter: RPM = 2156220 / raw */
	if (raw < 150)
		return 0;

	return ALG_FAN_CLEVO_TACH_NUM / raw;
}

static int alg_fan_refresh_locked(struct alg_fan_priv *priv, bool force)
{
	u32 r70 = 0, r63 = 0, r64 = 0, r77 = 0;
	int ret;

	if (!force && priv->cache_valid &&
	    time_before(jiffies, priv->last_refresh_jiffies + msecs_to_jiffies(250)))
		return 0;

	ret = alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_GET_FAN12_RPM, 0, &r70);
	if (ret)
		return ret;

	ret = alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_FAN1_INFO, 0, &r63);
	if (ret)
		return ret;

	ret = alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_FAN2_INFO, 0, &r64);
	if (ret)
		return ret;

	priv->raw_cmd70 = r70;
	priv->raw_cmd63 = r63;
	priv->raw_cmd64 = r64;

	priv->raw_fan1 = r70 & 0xFFFF;
	priv->raw_fan2 = (r70 >> 16) & 0xFFFF;

	priv->duty1 = (r63 >> 16) & 0xFF;
	priv->temp1_remote = (r63 >> 8) & 0xFF;
	priv->temp1_local = r63 & 0xFF;

	priv->duty2 = (r64 >> 16) & 0xFF;
	priv->temp2_remote = (r64 >> 8) & 0xFF;
	priv->temp2_local = r64 & 0xFF;

	if (!alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_GET_FLEXICHARGER, 0, &r77) &&
	    r77 != 0xFFFFFFFFU) {
		priv->raw_cmd77 = r77;
		priv->flexi_supported = true;
		priv->flexi_enabled = (r77 & 0x01U) != 0;
		priv->flexi_start = (u8)((r77 >> 8) & 0xFFU);
		priv->flexi_stop = (u8)((r77 >> 16) & 0xFFU);
	}

	priv->last_refresh_jiffies = jiffies;
	priv->cache_valid = true;
	return 0;
}

static void alg_fan_normalize_flexi_bounds(u8 *start_pct, u8 *stop_pct)
{
	if (*stop_pct < ALG_FLEXI_MIN_STOP || *stop_pct > ALG_FLEXI_MAX_STOP)
		*stop_pct = ALG_FLEXI_DEFAULT_STOP;
	if (*start_pct < ALG_FLEXI_MIN_START || *start_pct > ALG_FLEXI_MAX_START ||
	    *start_pct >= *stop_pct) {
		u8 candidate = ALG_FLEXI_DEFAULT_START;
		if (candidate >= *stop_pct)
			candidate = (*stop_pct > ALG_FLEXI_MIN_START) ? (*stop_pct - 1) : ALG_FLEXI_MIN_START;
		*start_pct = candidate;
	}
}

static int alg_fan_apply_flexicharger_locked(struct alg_fan_priv *priv,
					     bool enable, u8 start_pct, u8 stop_pct)
{
	u32 arg_thresh, arg_en, ack = 0;
	int ret;

	if (!flexicharger_write)
		return -EACCES;

	if (start_pct < ALG_FLEXI_MIN_START || start_pct > ALG_FLEXI_MAX_START ||
	    stop_pct < ALG_FLEXI_MIN_STOP || stop_pct > ALG_FLEXI_MAX_STOP ||
	    start_pct >= stop_pct)
		return -EINVAL;

	/* Step 1: Set BSCP (start) & BTCP (stop) via SCMD 0x76 subcmd 0x06 */
	arg_thresh = ((u32)ALG_FLEXI_SUBCMD_THRESH << 24) |
		     (((u32)stop_pct & 0xFFU) << 8) |
		     ((u32)start_pct & 0xFFU);
	ret = alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_SET_FLEXICHARGER,
				   arg_thresh, &ack);
	if (ret)
		return ret;

	/* Step 2: Commit BAEE + ECMD(0xCB, BTCP, BSCP, BAEE) + Notify(BAT0, 0x80) */
	arg_en = ((u32)ALG_FLEXI_SUBCMD_ENABLE << 24) | (enable ? 1U : 0U);
	ret = alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_SET_FLEXICHARGER,
				   arg_en, &ack);
	if (ret)
		return ret;

	priv->cache_valid = false;
	return alg_fan_refresh_locked(priv, true);
}

static int alg_fan_restore_auto_locked(struct alg_fan_priv *priv, u32 bitmask)
{
	u32 ack = 0;
	int ret;

	if (!experimental_fan_write)
		return -EACCES;

	ret = alg_fan_wmi_call_u32(priv->wdev, ALG_WMI_CMD_SET_FAN_AUTO, bitmask, &ack);
	if (ret)
		return ret;

	if (bitmask & BIT(0))
		priv->manual_active[0] = false;
	if (bitmask & BIT(1))
		priv->manual_active[1] = false;
	priv->cache_valid = false;
	return 0;
}

static void alg_fan_watchdog_fn(struct work_struct *work)
{
	struct alg_fan_priv *priv = container_of(work, struct alg_fan_priv,
						 watchdog_work.work);

	mutex_lock(&priv->lock);
	if (experimental_fan_write &&
	    (priv->manual_active[0] || priv->manual_active[1])) {
		dev_warn(&priv->wdev->dev,
			 "alg-fan: userspace heartbeat expired (%us); restoring EC auto fan control (0x69)\n",
			 ALG_FAN_WATCHDOG_SECS);
		alg_fan_restore_auto_locked(priv, 0x0F);
	}
	mutex_unlock(&priv->lock);
}

/* -------------------------------------------------------------------------- */
/* hwmon interface                                                            */
/* -------------------------------------------------------------------------- */

static umode_t alg_fan_hwmon_is_visible(const void *drvdata,
					enum hwmon_sensor_types type,
					u32 attr, int channel)
{
	if (type == hwmon_fan) {
		if (attr == hwmon_fan_input || attr == hwmon_fan_label)
			return 0444;
	} else if (type == hwmon_pwm) {
		if (attr == hwmon_pwm_input || attr == hwmon_pwm_enable)
			return experimental_fan_write ? 0660 : 0444;
	}
	return 0;
}

static int alg_fan_hwmon_read(struct device *dev, enum hwmon_sensor_types type,
			      u32 attr, int channel, long *val)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int ret;

	if (channel < 0 || channel > 1)
		return -EINVAL;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, false);
	if (!ret) {
		if (type == hwmon_fan && attr == hwmon_fan_input) {
			u16 raw = (channel == 0) ? priv->raw_fan1 : priv->raw_fan2;
			*val = alg_fan_decode_rpm(raw);
		} else if (type == hwmon_pwm && attr == hwmon_pwm_input) {
			*val = (channel == 0) ? priv->duty1 : priv->duty2;
		} else if (type == hwmon_pwm && attr == hwmon_pwm_enable) {
			*val = priv->manual_active[channel] ? 1 : 2;
		} else {
			ret = -EOPNOTSUPP;
		}
	}
	mutex_unlock(&priv->lock);
	return ret;
}

static int alg_fan_hwmon_read_string(struct device *dev,
				     enum hwmon_sensor_types type,
				     u32 attr, int channel, const char **str)
{
	if (type == hwmon_fan && attr == hwmon_fan_label) {
		*str = (channel == 0) ? "CPU Fan" : "GPU Fan";
		return 0;
	}
	return -EOPNOTSUPP;
}

static int alg_fan_hwmon_write(struct device *dev, enum hwmon_sensor_types type,
			       u32 attr, int channel, long val)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	u32 arg, ack = 0;
	int ret = 0;

	if (!experimental_fan_write)
		return -EACCES;

	if (type != hwmon_pwm || channel < 0 || channel > 1)
		return -EOPNOTSUPP;

	mutex_lock(&priv->lock);
	if (attr == hwmon_pwm_enable) {
		if (val == 2) {
			ret = alg_fan_restore_auto_locked(priv, BIT(channel));
			if (!priv->manual_active[0] && !priv->manual_active[1])
				cancel_delayed_work(&priv->watchdog_work);
		} else if (val == 1) {
			priv->manual_active[channel] = true;
			if (priv->manual_duty[channel] < ALG_FAN_MIN_SAFE_PWM)
				priv->manual_duty[channel] = max_t(u8, priv->duty1, 128);
			mod_delayed_work(system_wq, &priv->watchdog_work,
					 msecs_to_jiffies(ALG_FAN_WATCHDOG_SECS * 1000U));
		} else {
			ret = -EINVAL;
		}
	} else if (attr == hwmon_pwm_input) {
		if (val < (long)ALG_FAN_MIN_SAFE_PWM || val > (long)ALG_FAN_MAX_PWM) {
			ret = -EINVAL;
		} else {
			priv->manual_duty[channel] = (u8)val;
			priv->manual_active[channel] = true;
			if (!priv->manual_active[1 - channel] &&
			    priv->manual_duty[1 - channel] < ALG_FAN_MIN_SAFE_PWM)
				priv->manual_duty[1 - channel] =
					max_t(u8, (channel == 0) ? priv->duty2 : priv->duty1,
					      ALG_FAN_MIN_SAFE_PWM);

			arg = ((u32)priv->manual_duty[0]) |
			      (((u32)priv->manual_duty[1]) << 8);
			ret = alg_fan_wmi_call_u32(priv->wdev,
						   ALG_WMI_CMD_SET_FAN_DUTY,
						   arg, &ack);
			priv->cache_valid = false;
			if (!ret)
				mod_delayed_work(system_wq, &priv->watchdog_work,
						 msecs_to_jiffies(ALG_FAN_WATCHDOG_SECS * 1000U));
		}
	} else {
		ret = -EOPNOTSUPP;
	}
	mutex_unlock(&priv->lock);
	return ret;
}

static const struct hwmon_ops alg_fan_hwmon_ops = {
	.is_visible = alg_fan_hwmon_is_visible,
	.read = alg_fan_hwmon_read,
	.read_string = alg_fan_hwmon_read_string,
	.write = alg_fan_hwmon_write,
};

static const struct hwmon_channel_info * const alg_fan_info[] = {
	HWMON_CHANNEL_INFO(fan,
			   HWMON_F_INPUT | HWMON_F_LABEL,
			   HWMON_F_INPUT | HWMON_F_LABEL),
	HWMON_CHANNEL_INFO(pwm,
			   HWMON_PWM_INPUT | HWMON_PWM_ENABLE,
			   HWMON_PWM_INPUT | HWMON_PWM_ENABLE),
	NULL
};

static const struct hwmon_chip_info alg_fan_chip_info = {
	.ops = &alg_fan_hwmon_ops,
	.info = alg_fan_info,
};

/* -------------------------------------------------------------------------- */
/* Extra hwmon sysfs attributes (state, raw_debug, capabilities)              */
/* -------------------------------------------------------------------------- */

static ssize_t state_show(struct device *dev, struct device_attribute *attr,
			  char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	unsigned int rpm1, rpm2, pct1, pct2;
	int ret;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	if (ret) {
		mutex_unlock(&priv->lock);
		return ret;
	}
	rpm1 = alg_fan_decode_rpm(priv->raw_fan1);
	rpm2 = alg_fan_decode_rpm(priv->raw_fan2);
	pct1 = DIV_ROUND_CLOSEST(priv->duty1 * 100U, 255U);
	pct2 = DIV_ROUND_CLOSEST(priv->duty2 * 100U, 255U);

	ret = sysfs_emit(
		buf,
		"version=%s;fan1_rpm=%u;fan2_rpm=%u;fan1_duty_pct=%u;fan2_duty_pct=%u;"
		"fan1_duty_raw=%u;fan2_duty_raw=%u;fan1_temp=%u;fan2_temp=%u;"
		"mode=%s;writes_enabled=%d;rpm_mode=%s\n",
		ALG_FAN_VERSION_STRING,
		rpm1, rpm2, pct1, pct2,
		priv->duty1, priv->duty2,
		priv->temp1_remote, priv->temp2_remote,
		(priv->manual_active[0] || priv->manual_active[1]) ? "manual" : "auto",
		experimental_fan_write ? 1 : 0,
		(rpm_mode == 1) ? "direct" : "clevo_tach");
	mutex_unlock(&priv->lock);
	return ret;
}
static DEVICE_ATTR_RO(state);

static ssize_t raw_debug_show(struct device *dev, struct device_attribute *attr,
			      char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	u8 pk0c[64];
	size_t pk_len = 0;
	u16 pk_rpm1 = 0, pk_rpm2 = 0, pk_rpm3 = 0;
	int ret, pk_ret;

	memset(pk0c, 0, sizeof(pk0c));

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	pk_ret = alg_fan_wmi_call_buf(priv->wdev, ALG_WMI_CMD_PK0C,
				      pk0c, sizeof(pk0c), &pk_len);
	if (!pk_ret && pk_len >= 8) {
		pk_rpm1 = get_unaligned_be16(&pk0c[2]);
		pk_rpm2 = get_unaligned_be16(&pk0c[4]);
		pk_rpm3 = get_unaligned_be16(&pk0c[6]);
	}

	if (ret) {
		mutex_unlock(&priv->lock);
		return ret;
	}

	ret = sysfs_emit(
		buf,
		"cmd70=0x%08x raw_fan1=0x%04x(%u) raw_fan2=0x%04x(%u)\n"
		"cmd63=0x%06x duty1=%u remote1=%u local1=%u\n"
		"cmd64=0x%06x duty2=%u remote2=%u local2=%u\n"
		"pk0c_status=%d pk0c_rpm1=%u pk0c_rpm2=%u pk0c_rpm3=%u\n",
		priv->raw_cmd70, priv->raw_fan1, priv->raw_fan1,
		priv->raw_fan2, priv->raw_fan2,
		priv->raw_cmd63, priv->duty1, priv->temp1_remote, priv->temp1_local,
		priv->raw_cmd64, priv->duty2, priv->temp2_remote, priv->temp2_local,
		pk_ret, pk_rpm1, pk_rpm2, pk_rpm3);
	mutex_unlock(&priv->lock);
	return ret;
}
static DEVICE_ATTR_RO(raw_debug);

static ssize_t capabilities_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	return sysfs_emit(
		buf,
		"protocol=acpi-wmi-wmbb\n"
		"guid=" ALG_WMBB_GUID_STR "\n"
		"read_cmds=0x0c,0x63,0x64,0x6e,0x70,0x77\n"
		"write_cmds=0x68,0x69,0x76\n"
		"writes_enabled=%d\n"
		"flexicharger_writable=%d\n"
		"min_safe_pwm=%u\n"
		"watchdog_secs=%u\n",
		experimental_fan_write ? 1 : 0,
		flexicharger_write ? 1 : 0,
		ALG_FAN_MIN_SAFE_PWM,
		ALG_FAN_WATCHDOG_SECS);
}
static DEVICE_ATTR_RO(capabilities);

static ssize_t flexicharger_state_show(struct device *dev,
				       struct device_attribute *attr, char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	if (ret) {
		mutex_unlock(&priv->lock);
		return ret;
	}
	ret = sysfs_emit(
		buf,
		"supported=%d;enabled=%d;start=%u;stop=%u;raw=0x%06x;writable=%d\n",
		priv->flexi_supported ? 1 : 0,
		priv->flexi_enabled ? 1 : 0,
		priv->flexi_start,
		priv->flexi_stop,
		priv->raw_cmd77 & 0x00FFFFFFU,
		flexicharger_write ? 1 : 0);
	mutex_unlock(&priv->lock);
	return ret;
}
static DEVICE_ATTR_RO(flexicharger_state);

static ssize_t flexicharger_config_show(struct device *dev,
					struct device_attribute *attr, char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	if (!ret)
		ret = sysfs_emit(buf, "%d %u %u\n",
				 priv->flexi_enabled ? 1 : 0,
				 priv->flexi_start,
				 priv->flexi_stop);
	mutex_unlock(&priv->lock);
	return ret;
}

static ssize_t flexicharger_config_store(struct device *dev,
					 struct device_attribute *attr,
					 const char *buf, size_t count)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int en = -1;
	unsigned int s = 0, e = 0;
	u8 start_pct, stop_pct;
	int n, ret;

	if (!flexicharger_write)
		return -EACCES;

	n = sscanf(buf, "%d %u %u", &en, &s, &e);
	if (n < 1)
		n = sscanf(buf, "enable=%d start=%u stop=%u", &en, &s, &e);
	if (n != 1 && n != 3)
		return -EINVAL;
	if (en != 0 && en != 1)
		return -EINVAL;

	mutex_lock(&priv->lock);
	alg_fan_refresh_locked(priv, false);
	if (n == 3) {
		if (s < ALG_FLEXI_MIN_START || s > ALG_FLEXI_MAX_START ||
		    e < ALG_FLEXI_MIN_STOP || e > ALG_FLEXI_MAX_STOP || s >= e) {
			mutex_unlock(&priv->lock);
			return -EINVAL;
		}
		start_pct = (u8)s;
		stop_pct = (u8)e;
	} else {
		start_pct = priv->flexi_start;
		stop_pct = priv->flexi_stop;
		alg_fan_normalize_flexi_bounds(&start_pct, &stop_pct);
	}
	ret = alg_fan_apply_flexicharger_locked(priv, en == 1, start_pct, stop_pct);
	mutex_unlock(&priv->lock);
	return ret ? ret : count;
}
static struct device_attribute dev_attr_flexicharger_config = {
	.attr = { .name = "flexicharger_config", .mode = 0660 },
	.show = flexicharger_config_show,
	.store = flexicharger_config_store,
};

static ssize_t charge_control_enable_show(struct device *dev,
					  struct device_attribute *attr, char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	if (!ret)
		ret = sysfs_emit(buf, "%d\n", priv->flexi_enabled ? 1 : 0);
	mutex_unlock(&priv->lock);
	return ret;
}

static ssize_t charge_control_enable_store(struct device *dev,
					   struct device_attribute *attr,
					   const char *buf, size_t count)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	unsigned int en = 0;
	u8 start_pct, stop_pct;
	int ret;

	if (!flexicharger_write)
		return -EACCES;
	if (kstrtouint(buf, 10, &en) || (en != 0 && en != 1))
		return -EINVAL;

	mutex_lock(&priv->lock);
	alg_fan_refresh_locked(priv, false);
	start_pct = priv->flexi_start;
	stop_pct = priv->flexi_stop;
	alg_fan_normalize_flexi_bounds(&start_pct, &stop_pct);
	ret = alg_fan_apply_flexicharger_locked(priv, en == 1, start_pct, stop_pct);
	mutex_unlock(&priv->lock);
	return ret ? ret : count;
}
static struct device_attribute dev_attr_charge_control_enable = {
	.attr = { .name = "charge_control_enable", .mode = 0660 },
	.show = charge_control_enable_show,
	.store = charge_control_enable_store,
};

static ssize_t charge_control_start_threshold_show(struct device *dev,
						   struct device_attribute *attr, char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	if (!ret)
		ret = sysfs_emit(buf, "%u\n", priv->flexi_start);
	mutex_unlock(&priv->lock);
	return ret;
}

static ssize_t charge_control_start_threshold_store(struct device *dev,
						    struct device_attribute *attr,
						    const char *buf, size_t count)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	unsigned int val = 0;
	u8 stop_pct;
	int ret;

	if (!flexicharger_write)
		return -EACCES;
	if (kstrtouint(buf, 10, &val) ||
	    val < ALG_FLEXI_MIN_START || val > ALG_FLEXI_MAX_START)
		return -EINVAL;

	mutex_lock(&priv->lock);
	alg_fan_refresh_locked(priv, false);
	stop_pct = priv->flexi_stop;
	if (stop_pct < ALG_FLEXI_MIN_STOP || stop_pct > ALG_FLEXI_MAX_STOP)
		stop_pct = ALG_FLEXI_DEFAULT_STOP;
	if (val >= stop_pct) {
		mutex_unlock(&priv->lock);
		return -EINVAL;
	}
	ret = alg_fan_apply_flexicharger_locked(priv, priv->flexi_enabled, (u8)val, stop_pct);
	mutex_unlock(&priv->lock);
	return ret ? ret : count;
}
static struct device_attribute dev_attr_charge_control_start_threshold = {
	.attr = { .name = "charge_control_start_threshold", .mode = 0660 },
	.show = charge_control_start_threshold_show,
	.store = charge_control_start_threshold_store,
};

static ssize_t charge_control_end_threshold_show(struct device *dev,
						 struct device_attribute *attr, char *buf)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	int ret;

	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	if (!ret)
		ret = sysfs_emit(buf, "%u\n", priv->flexi_stop);
	mutex_unlock(&priv->lock);
	return ret;
}

static ssize_t charge_control_end_threshold_store(struct device *dev,
						  struct device_attribute *attr,
						  const char *buf, size_t count)
{
	struct alg_fan_priv *priv = dev_get_drvdata(dev);
	unsigned int val = 0;
	u8 start_pct;
	int ret;

	if (!flexicharger_write)
		return -EACCES;
	if (kstrtouint(buf, 10, &val) ||
	    val < ALG_FLEXI_MIN_STOP || val > ALG_FLEXI_MAX_STOP)
		return -EINVAL;

	mutex_lock(&priv->lock);
	alg_fan_refresh_locked(priv, false);
	start_pct = priv->flexi_start;
	if (start_pct < ALG_FLEXI_MIN_START || start_pct > ALG_FLEXI_MAX_START ||
	    start_pct >= val) {
		start_pct = ALG_FLEXI_DEFAULT_START;
		if (start_pct >= val)
			start_pct = (val > ALG_FLEXI_MIN_START) ? (u8)(val - 1) : ALG_FLEXI_MIN_START;
	}
	ret = alg_fan_apply_flexicharger_locked(priv, priv->flexi_enabled, start_pct, (u8)val);
	mutex_unlock(&priv->lock);
	return ret ? ret : count;
}
static struct device_attribute dev_attr_charge_control_end_threshold = {
	.attr = { .name = "charge_control_end_threshold", .mode = 0660 },
	.show = charge_control_end_threshold_show,
	.store = charge_control_end_threshold_store,
};

static struct attribute *alg_fan_attrs[] = {
	&dev_attr_state.attr,
	&dev_attr_raw_debug.attr,
	&dev_attr_capabilities.attr,
	&dev_attr_flexicharger_state.attr,
	&dev_attr_flexicharger_config.attr,
	&dev_attr_charge_control_enable.attr,
	&dev_attr_charge_control_start_threshold.attr,
	&dev_attr_charge_control_end_threshold.attr,
	NULL,
};
ATTRIBUTE_GROUPS(alg_fan);

/* -------------------------------------------------------------------------- */
/* WMI driver lifecycle                                                       */
/* -------------------------------------------------------------------------- */

static bool alg_fan_is_verified_al15g52(void)
{
	const char *vendor = dmi_get_system_info(DMI_SYS_VENDOR);
	const char *product = dmi_get_system_info(DMI_PRODUCT_NAME);
	const char *board = dmi_get_system_info(DMI_BOARD_NAME);
	const char *bios = dmi_get_system_info(DMI_BIOS_VERSION);

	if (!vendor || !*vendor || !strstr(vendor, "Acer"))
		return false;
	if ((!product || !strstr(product, "AL15G-52")) &&
	    (!board || !strstr(board, "AL15G-52")))
		return false;
	if (!bios || !strstr(bios, "RAC7"))
		return false;
	return true;
}

static bool alg_fan_is_acer_alg_family(void)
{
	const char *vendor = dmi_get_system_info(DMI_SYS_VENDOR);
	const char *product = dmi_get_system_info(DMI_PRODUCT_NAME);
	const char *board = dmi_get_system_info(DMI_BOARD_NAME);
	const char *family = dmi_get_system_info(DMI_PRODUCT_FAMILY);

	if (!vendor || !strstr(vendor, "Acer"))
		return false;
	if ((product && (strstr(product, "Acer ALG") || strstr(product, "AL15G") || strstr(product, "AL16G"))) ||
	    (board && (strstr(board, "AL15G") || strstr(board, "AL16G"))) ||
	    (family && strstr(family, "Acer ALG")))
		return true;
	return false;
}

static int alg_fan_probe(struct wmi_device *wdev, const void *context)
{
	struct alg_fan_priv *priv;
	bool verified_hw = alg_fan_is_verified_al15g52();
	int ret;

	if (!verified_hw && !alg_fan_is_acer_alg_family() && !force_model) {
		dev_info(&wdev->dev,
			 "alg-fan: DMI does not match Acer ALG (pass force_model=1 to probe read-only); refusing bind\n");
		return -ENODEV;
	}

	if (!verified_hw && !force_unverified_write) {
		if (experimental_fan_write || flexicharger_write) {
			dev_warn(&wdev->dev,
				 "alg-fan: unverified Acer ALG model/BIOS; forcing strictly read-only telemetry mode\n");
		}
		experimental_fan_write = false;
		flexicharger_write = false;
	}

	priv = devm_kzalloc(&wdev->dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->wdev = wdev;
	mutex_init(&priv->lock);
	INIT_DELAYED_WORK(&priv->watchdog_work, alg_fan_watchdog_fn);
	dev_set_drvdata(&wdev->dev, priv);

	/* Perform one initial read-only probe so invalid hardware fails cleanly */
	mutex_lock(&priv->lock);
	ret = alg_fan_refresh_locked(priv, true);
	mutex_unlock(&priv->lock);
	if (ret) {
		dev_err(&wdev->dev, "alg-fan: initial read-only WMBB probe failed (%d)\n", ret);
		return ret;
	}

	priv->hwmon_dev = devm_hwmon_device_register_with_info(
		&wdev->dev, "alg_fan", priv, &alg_fan_chip_info, alg_fan_groups);
	if (IS_ERR(priv->hwmon_dev))
		return PTR_ERR(priv->hwmon_dev);

	dev_info(&wdev->dev,
		 "alg-fan v%s loaded (%s mode; raw_fan1=%u raw_fan2=%u)\n",
		 ALG_FAN_VERSION_STRING,
		 experimental_fan_write ? "read-write watchdog" : "read-only",
		 priv->raw_fan1, priv->raw_fan2);
	return 0;
}

static void alg_fan_remove(struct wmi_device *wdev)
{
	struct alg_fan_priv *priv = dev_get_drvdata(&wdev->dev);

	cancel_delayed_work_sync(&priv->watchdog_work);
	mutex_lock(&priv->lock);
	if (experimental_fan_write &&
	    (priv->manual_active[0] || priv->manual_active[1])) {
		alg_fan_restore_auto_locked(priv, 0x0F);
	}
	mutex_unlock(&priv->lock);
}

static void alg_fan_shutdown(struct wmi_device *wdev)
{
	alg_fan_remove(wdev);
}

static const struct wmi_device_id alg_fan_id_table[] = {
	{ ALG_WMBB_GUID_STR, NULL },
	{ }
};
MODULE_DEVICE_TABLE(wmi, alg_fan_id_table);

static struct wmi_driver alg_fan_driver = {
	.driver = {
		.name = "alg_fan",
	},
	.id_table = alg_fan_id_table,
	.probe = alg_fan_probe,
	.remove = alg_fan_remove,
	.shutdown = alg_fan_shutdown,
};

module_wmi_driver(alg_fan_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Acer Control Center Linux Contributors");
MODULE_DESCRIPTION("Acer ALG AL15G-52 WMBB Fan Telemetry & Watchdog-Guarded Control Driver");
MODULE_VERSION(ALG_FAN_VERSION_STRING);
