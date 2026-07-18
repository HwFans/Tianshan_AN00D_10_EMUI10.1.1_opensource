/*
 * vbus_channel_charger.h
 *
 * charger otg for vbus channel driver
 *
 * Copyright (c) 2019-2019 Huawei Technologies Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 */

#ifndef _VBUS_CHANNEL_CHARGER_H_
#define _VBUS_CHANNEL_CHARGER_H_

struct charger_otg_device_ops {
	const char *chip_name;
	int (*otg_set_charger_enable)(bool enable);
	int (*otg_set_enable)(bool en);
	int (*otg_set_current)(u32 uA);
	int (*otg_set_watchdog_timer)(int value);
	int (*otg_reset_watchdog_timer)(void);
	int (*otg_set_switch_mode)(int mode);
};

#endif /* _VBUS_CHANNEL_CHARGER_H_ */
