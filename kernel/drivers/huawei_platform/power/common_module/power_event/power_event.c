/*
 * power_event.c
 *
 * event for power module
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

#include <huawei_platform/power/common_module/power_event.h>
#include <huawei_platform/power/common_module/power_sysfs.h>
#include <huawei_platform/power/common_module/power_cmdline.h>
#include <huawei_platform/log/hw_log.h>
#include <huawei_platform/power/direct_charger/direct_charger.h>
#include <huawei_platform/power/huawei_charger_null.h>
//#include <huawei_platform/power/huawei_charger_uevent.h>
//#include <linux/mfd/hisi_pmic.h>
//#include <linux/power/hisi/hisi_bci_battery.h>

#define HWLOG_TAG power_event
HWLOG_REGIST();

struct power_event_dev *g_power_event_dev;
static BLOCKING_NOTIFIER_HEAD(g_power_event_nh);

static struct power_event_dev *power_event_get_dev(void)
{
	if (!g_power_event_dev) {
		hwlog_err("g_power_event_dev is null\n");
		return NULL;
	}

	return g_power_event_dev;
}

static void power_event_notify_uevent(struct power_event_dev *l_dev, void *data)
{
	char uevent_buf[POWER_EVENT_NOTIFY_SIZE] = { 0 };
	char *envp[POWER_EVENT_NOTIFY_NUM] = { uevent_buf, NULL };
	struct power_event_notify_data *n_data = NULL;
	int i, ret;

	if (!l_dev || !l_dev->sysfs_ne)
		return;

	n_data = (struct power_event_notify_data *)data;
	if (!n_data || !n_data->event) {
		hwlog_err("n_data or event is null\n");
		return;
	}

	if (n_data->event_len >= POWER_EVENT_NOTIFY_SIZE) {
		hwlog_err("event_len is invalid\n");
		return;
	}

	for (i = 0; i < n_data->event_len; i++)
		uevent_buf[i] = n_data->event[i];
	hwlog_info("receive uevent_buf %s\n", uevent_buf);

	ret = kobject_uevent_env(l_dev->sysfs_ne, KOBJ_CHANGE, envp);
	if (ret < 0)
		hwlog_err("notify uevent fail, ret=%d\n", ret);
}

static void power_event_notify_sysfs(struct power_event_dev *l_dev,
	const char *attr)
{
	if (!l_dev || !l_dev->sysfs_ne)
		return;

	sysfs_notify(l_dev->sysfs_ne, NULL, attr);
}

static void power_event_vbus_check(struct power_event_dev *l_dev)
{
#ifdef CONFIG_DIRECT_CHARGER
	if (direct_charge_in_charging_stage() == DC_IN_CHARGING_STAGE)
		return;
#endif /* CONFIG_DIRECT_CHARGER */

	hwlog_info("vbus_state=%d, cnts=%d\n",
		l_dev->vbus_state, l_dev->vbus_absent_cnt);

	if (hisi_pmic_get_vbus_status() == 0) {
		if (l_dev->vbus_absent_cnt++ < VBUS_ABSENT_CNTS)
			return;

		l_dev->vbus_state = POWER_EVENT_ABSENT;
		charge_send_uevent(VCHRG_STOP_CHARGING_EVENT);
		sysfs_notify(l_dev->sysfs_ne, NULL, "vbus_state");
	} else {
		l_dev->vbus_state = POWER_EVENT_PRESENT;
		l_dev->vbus_absent_cnt = 0;
	}
}

static void power_event_vbus_check_work(struct work_struct *work)
{
	struct power_event_dev *l_dev = power_event_get_dev();

	if (!l_dev)
		return;

	if (!power_cmdline_is_powerdown_charging_mode())
		return;

	power_event_vbus_check(l_dev);
	schedule_delayed_work(&l_dev->vbus_check_work,
		msecs_to_jiffies(VBUS_CHECK_WORK_TIME));
}

static int power_event_notifier_call(struct notifier_block *nb,
	unsigned long event, void *data)
{
	struct power_event_dev *l_dev = power_event_get_dev();

	if (!l_dev)
		return NOTIFY_OK;

	hwlog_info("receive event %d\n", event);

	switch (event) {
	case POWER_EVENT_NE_USB_DISCONNECT:
	case POWER_EVENT_NE_WIRELESS_DISCONNECT:
		/* ignore repeat event */
		if (l_dev->connect_state == POWER_EVENT_DISCONNECT)
			break;
		l_dev->connect_state = POWER_EVENT_DISCONNECT;
		power_event_notify_sysfs(l_dev, "connect_state");
		break;
	case POWER_EVENT_NE_USB_CONNECT:
	case POWER_EVENT_NE_WIRELESS_CONNECT:
		/* ignore repeat event */
		if (l_dev->connect_state == POWER_EVENT_CONNECT)
			break;
		l_dev->connect_state = POWER_EVENT_CONNECT;
		power_event_notify_sysfs(l_dev, "connect_state");
		break;
	case POWER_EVENT_NE_VBUS_CHECK:
		schedule_delayed_work(&l_dev->vbus_check_work,
			msecs_to_jiffies(VBUS_CHECK_WORK_TIME));
		break;
	case POWER_EVENT_NE_AUTH_DC_SC:
	case POWER_EVENT_NE_AUTH_WL_SC:
	case POWER_EVENT_NE_UI_CABLE_TYPE:
	case POWER_EVENT_NE_UI_MAX_POWER:
	case POWER_EVENT_NE_UI_WL_OFF_POS:
	case POWER_EVENT_NE_UI_WATER_STATUS:
		power_event_notify_uevent(l_dev, data);
		break;
	default:
		hwlog_info("unknown notifier event\n");
		break;
	}

	return NOTIFY_OK;
}

static int power_event_notifier_chain_register(struct notifier_block *nb)
{
	if (!nb) {
		hwlog_err("nb is null\n");
		return NOTIFY_OK;
	}

	return blocking_notifier_chain_register(&g_power_event_nh, nb);
}

static int power_event_notifier_chain_unregister(struct notifier_block *nb)
{
	if (!nb) {
		hwlog_err("nb is null\n");
		return NOTIFY_OK;
	}

	return blocking_notifier_chain_unregister(&g_power_event_nh, nb);
}

void power_event_notify(unsigned long event, void *data)
{
	blocking_notifier_call_chain(&g_power_event_nh, event, data);
}

#ifdef CONFIG_SYSFS
static ssize_t power_event_sysfs_show(struct device *dev,
	struct device_attribute *attr, char *buf);

static struct power_sysfs_attr_info power_event_sysfs_field_tbl[] = {
	power_sysfs_attr_ro(power_event, 0440, POWER_EVENT_SYSFS_CONNECT_STATE, connect_state),
	power_sysfs_attr_ro(power_event, 0440, POWER_EVENT_SYSFS_VBUS_STATE, vbus_state),
};

#define POWER_EVENT_SYSFS_ATTRS_SIZE  ARRAY_SIZE(power_event_sysfs_field_tbl)

static struct attribute *power_event_sysfs_attrs[POWER_EVENT_SYSFS_ATTRS_SIZE + 1];

static const struct attribute_group power_event_sysfs_attr_group = {
	.attrs = power_event_sysfs_attrs,
};

static void power_event_sysfs_init_attrs(void)
{
	int s;

	for (s = 0; s < POWER_EVENT_SYSFS_ATTRS_SIZE; s++)
		power_event_sysfs_attrs[s] = &power_event_sysfs_field_tbl[s].attr.attr;

	power_event_sysfs_attrs[s] = NULL;
}

static struct power_sysfs_attr_info *power_event_sysfs_field_lookup(
	const char *name)
{
	int s;

	for (s = 0; s < POWER_EVENT_SYSFS_ATTRS_SIZE; s++) {
		if (!strncmp(name,
			power_event_sysfs_field_tbl[s].attr.attr.name,
			strlen(name)))
			break;
	}

	if (s >= POWER_EVENT_SYSFS_ATTRS_SIZE)
		return NULL;

	return &power_event_sysfs_field_tbl[s];
}

static ssize_t power_event_sysfs_show(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct power_sysfs_attr_info *info = NULL;
	struct power_event_dev *l_dev = power_event_get_dev();

	if (!l_dev)
		return -EINVAL;

	info = power_event_sysfs_field_lookup(attr->attr.name);
	if (!info) {
		hwlog_err("get sysfs entries failed\n");
		return -EINVAL;
	}

	switch (info->name) {
	case POWER_EVENT_SYSFS_CONNECT_STATE:
		return scnprintf(buf, PAGE_SIZE, "%d\n", l_dev->connect_state);
	case POWER_EVENT_SYSFS_VBUS_STATE:
		return scnprintf(buf, PAGE_SIZE, "%d\n", l_dev->vbus_state);
	default:
		hwlog_err("invalid sysfs_name\n");
		return 0;
	}
}

static struct device *power_event_sysfs_create_group(void)
{
	power_event_sysfs_init_attrs();
	return power_sysfs_create_group("hw_power", "power_event",
		&power_event_sysfs_attr_group);
}

static void power_event_sysfs_remove_group(struct device *dev)
{
	power_sysfs_remove_group(dev, &power_event_sysfs_attr_group);
}
#else
static inline struct device *power_event_sysfs_create_group(void)
{
	return NULL;
}

static inline void power_event_sysfs_remove_group(struct device *dev)
{
}
#endif /* CONFIG_SYSFS */

static int __init power_event_init(void)
{
	int ret;
	struct power_event_dev *l_dev = NULL;

	l_dev = kzalloc(sizeof(*l_dev), GFP_KERNEL);
	if (!l_dev)
		return -ENOMEM;

	g_power_event_dev = l_dev;
	l_dev->nb.notifier_call = power_event_notifier_call;
	ret = power_event_notifier_chain_register(&l_dev->nb);
	if (ret)
		goto fail_free_mem;

	INIT_DELAYED_WORK(&l_dev->vbus_check_work,
		power_event_vbus_check_work);
	l_dev->dev = power_event_sysfs_create_group();
	if (l_dev->dev)
		l_dev->sysfs_ne = &l_dev->dev->kobj;
	l_dev->connect_state = POWER_EVENT_INVAID;
	l_dev->vbus_state = POWER_EVENT_INVAID;

	return 0;

fail_free_mem:
	kfree(l_dev);
	g_power_event_dev = NULL;

	return ret;
}

static void __exit power_event_exit(void)
{
	struct power_event_dev *l_dev = g_power_event_dev;

	if (!l_dev)
		return;

	cancel_delayed_work(&l_dev->vbus_check_work);
	power_event_notifier_chain_unregister(&l_dev->nb);
	power_event_sysfs_remove_group(l_dev->dev);
	kfree(l_dev);
	g_power_event_dev = NULL;
}

fs_initcall_sync(power_event_init);
module_exit(power_event_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("power event module driver");
MODULE_AUTHOR("Huawei Technologies Co., Ltd.");
