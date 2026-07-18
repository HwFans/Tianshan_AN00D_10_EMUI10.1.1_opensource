/*
 * sensor_sysfs.c
 *
 * code for sensor debug sysfs
 *
 * Copyright (c) 2020- Huawei Technologies Co., Ltd.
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

#include <linux/delay.h>
#include <linux/of.h>
#include <charger_type.h>

#include "sensor_scp.h"
#include "securec.h"
#include "sensor_para.h"

#define pr_fmt(fmt) "[scp_sysfs] " fmt

#define DECIMAL       10
#define TIMEOUT       1000

enum {
	CALI_FOOL_NULL,
	CALI_FOOL_USB,
};

static uint8_t als_cali_fool_type;
static struct class *sensors_class;
static struct scp_ctrl_t scp_sysfs;
static unsigned int scp_sensor_delay[SENSOR_TYPE_SENSOR_MAX];
static int fingersense_enabled;
int finger_scp_data_update_ready;
struct finger_para_t *fg_para_latch;
#define MAX_FINGER_SENSE_DATA_CNT   128
#define FINGER_SENSE_MAX_SIZE       (MAX_FINGER_SENSE_DATA_CNT * sizeof(short))
#define MAX_LATCH_DATA_SIZE         1024
#define MAX_FINGER_RING_CNT         256
#define SENSOR_DELAY_DEFAULT        10000000 // 10 ms

// here define selftest sysfs for special sensors, if need then add
static ssize_t store_selftest(struct device *dev, struct device_attribute *attr,
	const char *buf, size_t size)
{
	int ret;
	unsigned long val = 0;

	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);
	CHECK_SENSOR_COOKIE(data);

	if (kstrtoul(buf, DECIMAL, &val))
		return -EINVAL;

	pr_info("do self test: sensortype = %d, val= %lu!\n",
		data->sensor_type, val);
	scp_sysfs.delay = scp_sensor_delay[data->sensor_type];
	scp_sysfs.sensor_type = data->sensor_type;

	if (val != 1)
		return size;

	scp_sysfs.action = HF_MANAGER_SENSOR_ENABLE;
	ret = send_scp_ctrl_cmd(&scp_sysfs);
	if (ret < 0)
		return -EINVAL;

	scp_sysfs.action = HF_MANAGER_SENSOR_SELFTEST;
	ret = send_scp_ctrl_cmd(&scp_sysfs);
	if (ret < 0)
		return -EINVAL;

	return size;
}

static ssize_t show_selftest(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	int rst;

	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);
	CHECK_SENSOR_COOKIE(data);

	rst = scp_sensor_test_result(data->sensor_type, SCP_SENSOR_SELFTEST);
	pr_info("selftest type = %d, rst= %d\n", data->sensor_type, rst);

	scp_sysfs.delay = scp_sensor_delay[data->sensor_type];
	scp_sysfs.sensor_type = data->sensor_type;
	scp_sysfs.action = HF_MANAGER_SENSOR_DISABLE;
	send_scp_ctrl_cmd(&scp_sysfs);

	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1, "%d\n", rst);
}

static DEVICE_ATTR(self_test, 0660, show_selftest, store_selftest);

static ssize_t show_selftest_timeout(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);

	CHECK_SENSOR_COOKIE(data);

	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1, "%d\n", TIMEOUT);
}

static DEVICE_ATTR(self_test_timeout, 0440, show_selftest_timeout, NULL);

static ssize_t show_calibrate_timeout(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);

	CHECK_SENSOR_COOKIE(data);
	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1, "%d\n", TIMEOUT);
}

static DEVICE_ATTR(calibrate_timeout, 0440, show_calibrate_timeout, NULL);

static void set_als_calibration_oder(uint8_t cali_oder)
{
	struct als_para_t *als_priv = NULL;

	als_priv = get_sensor_share_mem_addr(SHR_MEM_TYPE_ALS);
	if (als_priv == NULL) {
		pr_err("%s: get als para fail", __func__);
		return;
	}

	als_priv->cali_oder = cali_oder;
}

static void set_sar_custom_cmd(uint8_t cali_oder)
{
	int ret;

	ret = send_scp_custom_cmd(SENSOR_TYPE_SAR, cali_oder);
	if (ret)
		pr_err("%s : hf_client_find_sensor sar fail!\n", __func__);
}

static void set_sensor_calibration_oder(uint8_t cali_oder, int sensor_type)
{
	switch (sensor_type) {
	case SENSOR_TYPE_LIGHT:
		set_als_calibration_oder(cali_oder);
		break;

	case SENSOR_TYPE_SAR:
		set_sar_custom_cmd(cali_oder);
		break;

	default:
		pr_info("%s: sensor %d not support!\n", __func__, sensor_type);
		break;
	}
}

static int check_sensor_calibration_fool(int sensor_type)
{
	int ret;
	enum charger_type als_charger_type;

	if (sensor_type != SENSOR_TYPE_LIGHT)
		return 0;

	if (als_cali_fool_type == CALI_FOOL_USB) {
		als_charger_type = mt_get_charger_type();
		pr_info("%s : charger = %d\n", __func__, als_charger_type);

		if (als_charger_type != STANDARD_HOST) {
			pr_info("%s : device is not in test equipment\n", __func__);
			return -EINVAL;
		}
	}

	return 0;
}

static ssize_t store_calibrate(struct device *dev,
	struct device_attribute *attr, const char *buf, size_t size)
{
	unsigned long val = 0;
	int ret;
	enum charger_type als_charger_type;

	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);
	CHECK_SENSOR_COOKIE(data);

	if (kstrtoul(buf, DECIMAL, &val))
		return -EINVAL;

	pr_info("%s : sensor type = %d, cmd = %lu!\n", __func__,
		data->sensor_type, val);

	ret = check_sensor_calibration_fool(data->sensor_type);
	if (ret < 0)
		return -EINVAL;

	set_sensor_calibration_oder((uint8_t)val, data->sensor_type);
	scp_sysfs.delay = scp_sensor_delay[data->sensor_type];
	scp_sysfs.sensor_type = data->sensor_type;
	scp_sysfs.action = HF_MANAGER_SENSOR_ENABLE;
	ret = send_scp_ctrl_cmd(&scp_sysfs);
	if (ret < 0)
		return -EINVAL;

	if (data->sensor_type == SENSOR_TYPE_LIGHT)
		msleep(350); // wait for als data steady

	scp_sysfs.action = HF_MANAGER_SENSOR_ENABLE_CALI;
	ret = send_scp_ctrl_cmd(&scp_sysfs);
	if (ret < 0)
		return -EINVAL;

	return size;
}

static ssize_t show_calibrate(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	int rst;

	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);
	CHECK_SENSOR_COOKIE(data);

	rst = scp_sensor_test_result(data->sensor_type, SCP_SENSOR_CALI);
	pr_info("%s : sensor type = %d, rst= %d\n", __func__,
		data->sensor_type, rst);

	scp_sysfs.delay = scp_sensor_delay[data->sensor_type];
	scp_sysfs.sensor_type = data->sensor_type;
	scp_sysfs.action = HF_MANAGER_SENSOR_DISABLE;
	send_scp_ctrl_cmd(&scp_sysfs);

	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1, "%d\n", rst);
}

static DEVICE_ATTR(calibrate, 0660, show_calibrate, store_calibrate);

static struct attribute *acc_sensor_attrs[] = {
	&dev_attr_self_test.attr,
	&dev_attr_self_test_timeout.attr,
	&dev_attr_calibrate.attr,
	&dev_attr_calibrate_timeout.attr,
	NULL,
};

static const struct attribute_group acc_sensor_attrs_grp = {
	.attrs = acc_sensor_attrs,
};

static struct attribute *ps_sensor_attrs[] = {
	&dev_attr_calibrate.attr,
	&dev_attr_calibrate_timeout.attr,
	NULL,
};

static const struct attribute_group ps_sensor_attrs_grp = {
	.attrs = ps_sensor_attrs,
};

static struct attribute *als_sensor_attrs[] = {
	&dev_attr_calibrate.attr,
	&dev_attr_calibrate_timeout.attr,
	NULL,
};

static const struct attribute_group als_sensor_attrs_grp = {
	.attrs = als_sensor_attrs,
};

static struct attribute *mag_sensor_attrs[] = {
	&dev_attr_self_test.attr,
	&dev_attr_self_test_timeout.attr,
	NULL,
};

static const struct attribute_group mag_sensor_attrs_grp = {
	.attrs = mag_sensor_attrs,
};

static struct attribute *gyro_sensor_attrs[] = {
	&dev_attr_self_test.attr,
	&dev_attr_self_test_timeout.attr,
	&dev_attr_calibrate.attr,
	&dev_attr_calibrate_timeout.attr,
	NULL,
};

static const struct attribute_group gyro_sensor_attrs_grp = {
	.attrs = gyro_sensor_attrs,
};

static struct attribute *sar_sensor_attrs[] = {
	&dev_attr_calibrate.attr,
	&dev_attr_calibrate_timeout.attr,
	NULL,
};

static const struct attribute_group sar_sensor_attrs_grp = {
	.attrs = sar_sensor_attrs,
};

static struct sensor_cookie all_sensors[] = {
	{
		.sensor_type = SENSOR_TYPE_ACCELEROMETER,
		.name = "acc_sensor",
		.attrs_group = &acc_sensor_attrs_grp,
	},
	{
		.sensor_type = SENSOR_TYPE_PROXIMITY,
		.name = "ps_sensor",
		.attrs_group = &ps_sensor_attrs_grp,
	},
	{
		.sensor_type = SENSOR_TYPE_LIGHT,
		.name = "als_sensor",
		.attrs_group = &als_sensor_attrs_grp,
	},
	{
		.sensor_type = SENSOR_TYPE_MAGNETIC_FIELD,
		.name = "mag_sensor",
		.attrs_group = &mag_sensor_attrs_grp,
	},
	{
		.sensor_type = SENSOR_TYPE_GYROSCOPE,
		.name = "gyro_sensor",
		.attrs_group = &gyro_sensor_attrs_grp,
	},
	{
		.sensor_type = SENSOR_TYPE_SAR,
		.name = "cap_prox_sensor",
		.attrs_group = &sar_sensor_attrs_grp,
	},
};

// here define sensor name info for every phy sensor
static ssize_t sensor_show_ACC_info(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_info sensor_name;
	int ret;

	CHECK_NULL_ERR(buf);
	ret = scp_get_sensor_info(SENSOR_TYPE_ACCELEROMETER, &sensor_name);

	if (ret < 0) {
		pr_err("%s : fail\n", __func__);
		return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "unsupport\n");
	}

	return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "%s\n", sensor_name.name);
}

static ssize_t sensor_show_MAG_info(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_info sensor_name;
	int ret;

	CHECK_NULL_ERR(buf);
	ret = scp_get_sensor_info(SENSOR_TYPE_MAGNETIC_FIELD, &sensor_name);

	if (ret < 0) {
		pr_err("%s : fail\n", __func__);
		return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "unsupport\n");
	}

	return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "%s\n", sensor_name.name);
}

static ssize_t sensor_show_GYRO_info(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_info sensor_name;
	int ret;

	CHECK_NULL_ERR(buf);
	ret = scp_get_sensor_info(SENSOR_TYPE_GYROSCOPE, &sensor_name);

	if (ret < 0) {
		pr_err("%s : fail\n", __func__);
		return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "unsupport\n");
	}

	return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "%s\n", sensor_name.name);
}

static ssize_t sensor_show_ALS_info(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_info sensor_name;
	int ret;

	CHECK_NULL_ERR(buf);
	ret = scp_get_sensor_info(SENSOR_TYPE_LIGHT, &sensor_name);

	if (ret < 0) {
		pr_err("%s : fail\n", __func__);
		return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "unsupport\n");
	}

	return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "%s\n", sensor_name.name);
}

static ssize_t sensor_show_SAR_info(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_info sensor_name;
	int ret;

	CHECK_NULL_ERR(buf);
	ret = scp_get_sensor_info(SENSOR_TYPE_SAR, &sensor_name);

	if (ret < 0) {
		pr_err("%s : fail\n", __func__);
		return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "unsupport\n");
	}

	return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "%s\n", sensor_name.name);
}

static ssize_t sensor_show_PS_info(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_info sensor_name;
	int ret;

	CHECK_NULL_ERR(buf);
	ret = scp_get_sensor_info(SENSOR_TYPE_PROXIMITY, &sensor_name);

	if (ret < 0) {
		pr_err("%s : fail\n", __func__);
		return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "unsupport\n");
	}

	return snprintf_s(buf, PAGE_SIZE, PAGE_SIZE - 1, "%s\n", sensor_name.name);
}

static ssize_t store_fg_sense_enable(struct device *dev,
	struct device_attribute *attr, const char *buf, size_t size)
{
	unsigned long val = 0;
	int ret;

	if (!buf)
		return -EINVAL;

	if (strict_strtoul(buf, 10, &val)) {
		pr_err("%s finger enable val %lu invalid", __func__, val);
		return -EINVAL;
	}

	pr_info("%s: finger sense enable val %ld\n", __func__, val);
	if ((val != 0) && (val != 1)) {
		pr_err("%s finger sense set enable fail, invalid val\n",
			__func__);
		return size;
	}

	if (fingersense_enabled == val) {
		pr_err("%s finger sense already current state\n", __func__);
		return size;
	}

	ret = scp_sensor_ctrl_enable(SENSOR_TYPE_FINGER_SENSE, val);
	if (ret) {
		pr_err("%s finger sense enable fail: %d\n", __func__, ret);
		return size;
	}
	fingersense_enabled = val;
	return size;
}

static ssize_t show_fg_sensor_enable(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	if (!buf)
		return -EINVAL;

	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1,
		"%d\n", fingersense_enabled);
}

static ssize_t store_fg_req_data(struct device *dev,
	struct device_attribute *attr, const char *buf, size_t size)
{
	// consider vibrator
	pr_info("finger %s\n", __func__);
	if (!fingersense_enabled) {
		pr_err("%s finger sense not enable, dont req data\n", __func__);
		return size;
	}
	finger_scp_data_update_ready = 0;

	return size;
}

static void get_finger_share_mem_addr(void)
{
	static bool shr_finger_mem_ready;

	if (!shr_finger_mem_ready) {
		fg_para_latch = get_sensor_share_mem_addr(SHR_MEM_TYPE_FINGER);
		if (!fg_para_latch) {
			pr_err("finger share dram not ready\n");
			return;
		} else {
			pr_info("finger share dram ready\n");
			shr_finger_mem_ready = true;
		}
	}
}

static ssize_t show_fg_data_ready(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	if (!buf)
		return -EINVAL;

	get_finger_share_mem_addr();
	if (fg_para_latch)
		finger_scp_data_update_ready = fg_para_latch->finger_ready;

	pr_info("finger status = %d\n", finger_scp_data_update_ready);
	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1,
		"%d\n", finger_scp_data_update_ready);
}

static ssize_t show_fg_latch_data(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	int size = 0;
	int tail;
	int head_pos;
	int first_half_size;
	int sec_half_size;
	errno_t rt;

	get_finger_share_mem_addr();
	if (!fg_para_latch || !buf) {
		pr_err("%s: finger share memory pointer err\n", __func__);
		return size;
	}

	size = sizeof(fg_para_latch->fg_data) > FINGER_SENSE_MAX_SIZE ?
		FINGER_SENSE_MAX_SIZE : sizeof(fg_para_latch->fg_data);

	if ((!finger_scp_data_update_ready) || (!fingersense_enabled)) {
		pr_err("%s:fingersense zaxix not ready %d or not enable %d\n",
			__func__,
			finger_scp_data_update_ready, fingersense_enabled);
		return size;
	}

	tail = fg_para_latch->tail;
	pr_info("%s finger ring tail = %d\n", __func__, tail);
	if ((tail >= MAX_FINGER_RING_CNT) || (tail < 0)) {
		pr_err("%s : ring buffer tail pos err", __func__);
		return size;
	}

	if ((tail >= (MAX_FINGER_SENSE_DATA_CNT - 1)) &&
		(tail <= MAX_FINGER_RING_CNT - 1)) {
		head_pos = tail - 127; // calc 128 ring buf start size
		rt = memcpy_s(buf, FINGER_SENSE_MAX_SIZE,
			(char *)&fg_para_latch->fg_data[head_pos], size);
	} else {
		head_pos = MAX_FINGER_SENSE_DATA_CNT + 1 + tail;
		first_half_size = (MAX_FINGER_SENSE_DATA_CNT - tail - 1) * sizeof(short);
		rt = memcpy_s(buf, FINGER_SENSE_MAX_SIZE,
			(char *)&fg_para_latch->fg_data[head_pos],
			first_half_size);
		if (rt != EOK) {
			pr_err("finger copy err\n");
			return size;
		}
		sec_half_size = (tail + 1) * sizeof(short);
		rt = memcpy_s(buf + first_half_size,
			FINGER_SENSE_MAX_SIZE - first_half_size,
			(char *)&fg_para_latch->fg_data[0], sec_half_size);
	}
	if (rt != EOK)
		pr_err("finger data copy err\n");

	return size;
}

static DEVICE_ATTR(acc_info, 0444, sensor_show_ACC_info, NULL);
static DEVICE_ATTR(mag_info, 0444, sensor_show_MAG_info, NULL);
static DEVICE_ATTR(gyro_info, 0444, sensor_show_GYRO_info, NULL);
static DEVICE_ATTR(als_info, 0444, sensor_show_ALS_info, NULL);
static DEVICE_ATTR(sar_info, 0444, sensor_show_SAR_info, NULL);
static DEVICE_ATTR(ps_info, 0444, sensor_show_PS_info, NULL);
static DEVICE_ATTR(set_fingersense_enable, 0660, show_fg_sensor_enable,
	store_fg_sense_enable);
static DEVICE_ATTR(fingersense_req_data, 0220, NULL, store_fg_req_data);
static DEVICE_ATTR(fingersense_data_ready, 0440, show_fg_data_ready, NULL);
static DEVICE_ATTR(fingersense_latch_data, 0440, show_fg_latch_data, NULL);

static struct attribute *sensor_attributes[] = {
	&dev_attr_acc_info.attr,
	&dev_attr_mag_info.attr,
	&dev_attr_gyro_info.attr,
	&dev_attr_als_info.attr,
	&dev_attr_sar_info.attr,
	&dev_attr_ps_info.attr,
	&dev_attr_set_fingersense_enable.attr,
	&dev_attr_fingersense_req_data.attr,
	&dev_attr_fingersense_data_ready.attr,
	&dev_attr_fingersense_latch_data.attr,
	NULL
};

static const struct attribute_group sensor_node = {
	.attrs = sensor_attributes,
};

static struct platform_device sensor_input_info = {
	.name = "huawei_sensor",
	.id = -1,
};

// here define sensor enable/delay node for every sensor
static ssize_t show_enable(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);
	CHECK_SENSOR_COOKIE(data);

	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1, "%d\n", 1);
}

static ssize_t store_enable(struct device *dev, struct device_attribute *attr,
	const char *buf, size_t size)
{
	unsigned long val = 0;
	int ret;

	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);
	CHECK_SENSOR_COOKIE(data);

	if (kstrtoul(buf, 10, &val))
		return -EINVAL;

	pr_info("%s sensor-%d cmd = %lu!\n", __func__, data->sensor_type, val);
	scp_sysfs.delay = scp_sensor_delay[data->sensor_type];
	scp_sysfs.sensor_type = data->sensor_type;
	if (val == 0)
		scp_sysfs.action = HF_MANAGER_SENSOR_DISABLE;
	else
		scp_sysfs.action = HF_MANAGER_SENSOR_ENABLE;
	ret = send_scp_ctrl_cmd(&scp_sysfs);
	if (ret < 0)
		return -EINVAL;

	return size;
}

DEVICE_ATTR(enable, 0660, show_enable, store_enable);

static ssize_t store_set_delay(struct device *dev,
	struct device_attribute *attr, const char *buf, size_t size)
{
	unsigned long val = 0;

	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);

	if (kstrtoul(buf, 10, &val))
		return -EINVAL;

	CHECK_SENSOR_COOKIE(data);
	scp_sensor_delay[data->sensor_type] = val;

	return size;
}

static ssize_t show_set_delay(struct device *dev,
	struct device_attribute *attr, char *buf)
{
	struct sensor_cookie *data =
		(struct sensor_cookie *)dev_get_drvdata(dev);

	CHECK_SENSOR_COOKIE(data);

	return snprintf_s(buf, MAX_STR_SIZE, MAX_STR_SIZE - 1, "%d\n",
		scp_sensor_delay[data->sensor_type]);
}

DEVICE_ATTR(set_delay, 0660, show_set_delay, store_set_delay);

static struct attribute *sensors_attributes[] = {
	&dev_attr_enable.attr,
	&dev_attr_set_delay.attr,
	NULL,
};
static const struct attribute_group sensors_attr_group = {
	.attrs = sensors_attributes,
};

static const struct attribute_group *sensors_attr_groups[] = {
	&sensors_attr_group,
	NULL,
};

static void get_cali_fool_info(void)
{
	int ret;
	uint32_t type = 0;
	struct device_node* sensor_info_node = NULL;

	sensor_info_node = of_find_compatible_node(NULL, NULL, "huawei,huawei_sensor_info");
	if (sensor_info_node == NULL) {
		pr_err("%s :cannot find huawei_sensor_info from dts\n", __func__);
		als_cali_fool_type = 0; // default
		return;
	} else {
		ret = of_property_read_u32(sensor_info_node, "als_cali_fool", &type);
		if (!ret) {
			pr_info("%s : find als_cali_fool type = %u\n", __func__, type);
			als_cali_fool_type = type;
		} else {
			pr_err("%s : cannot find product_type from dts\n", __func__);
			als_cali_fool_type = 0; // default
		}
	}
}

static int sensors_register(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(all_sensors); ++i) {
		all_sensors[i].dev = device_create(sensors_class, NULL, 0,
			&all_sensors[i], all_sensors[i].name);
		if (!all_sensors[i].dev)
			return -1;

		if ((all_sensors[i].attrs_group) &&
			(sysfs_create_group(&all_sensors[i].dev->kobj,
			all_sensors[i].attrs_group)))
			pr_err("create files failed in %s\n", __func__);
	}
	return 0;
}

static void sensors_unregister(void)
{
	device_destroy(sensors_class, 0);
	class_destroy(sensors_class);
}

static void sensor_scp_sysfs_exit(void)
{
	sensors_unregister();
}

static void get_acc_gravity_direction(void)
{
	int ret;
	uint32_t direction = 0;
	struct device_node *direction_node = NULL;
	struct acc_para_t *acc_priv = NULL;

	direction_node = of_find_compatible_node(NULL, NULL, "huawei,huawei_sensor_info");
	if (direction_node == NULL) {
		pr_err("Cannot find acc_gravity_direction from dts\n");
		return;
	}

	acc_priv = get_sensor_share_mem_addr(SHR_MEM_TYPE_ACC);
	if (acc_priv == NULL) {
		pr_err("%s: get acc para fail", __func__);
		return;
	}
	acc_priv->lsm6dsm_direction = 0; // default lsm6dsm_direction
	acc_priv->bmi160_direction = 2; // default bmi160_direction

	ret = of_property_read_u32(direction_node, "lsm6dsm_direction", &direction);
	if (ret == 0) {
		acc_priv->lsm6dsm_direction = direction;
		pr_info("%s, get direction1 sucess : %u\n", __func__,
			acc_priv->lsm6dsm_direction);
	}

	ret = of_property_read_u32(direction_node, "bmi160_direction", &direction);
	if (ret == 0) {
		acc_priv->bmi160_direction = direction;
		pr_info("%s, get direction2 sucess : %u\n", __func__,
			acc_priv->bmi160_direction);
	}

	return;
}

static void get_product_id(void)
{
	int ret;
	uint32_t id = 0;
	struct device_node *sensor_node = NULL;
	struct sensor_para_t *sensor_para = NULL;

	sensor_para = get_sensor_share_mem_addr(SHR_MEM_TYPE_ALL);
	if (sensor_para == NULL) {
		pr_err("%s: get sensor para fail", __func__);
		return;
	}
	sensor_para->product_id = 0;

	sensor_node = of_find_compatible_node(NULL, NULL, "huawei,huawei_sensor_info");
	if (sensor_node == NULL) {
		pr_err("Cannot find product from dts\n");
		return;
	}

	ret = of_property_read_u32(sensor_node, "product_number", &id);
	if (ret == 0) {
		sensor_para->product_id = id;
		pr_info("%s, get id sucess : %u\n", __func__,
			sensor_para->product_id);
	}

	return;
}

static void sensor_delay_init(void)
{
	scp_sensor_delay[SENSOR_TYPE_ACCELEROMETER] = SENSOR_DELAY_DEFAULT;
	scp_sensor_delay[SENSOR_TYPE_MAGNETIC_FIELD] = SENSOR_DELAY_DEFAULT;
	scp_sensor_delay[SENSOR_TYPE_GYROSCOPE] = SENSOR_DELAY_DEFAULT;
}

static int __init sensor_scp_sysfs_init(void)
{
	int ret;

	pr_info("%s\n", __func__);
	sensors_class = class_create(THIS_MODULE, "sensors");
	if (IS_ERR(sensors_class))
		return PTR_ERR(sensors_class);
	sensors_class->dev_groups = sensors_attr_groups;
	sensors_register();

	ret = platform_device_register(&sensor_input_info);
	if (ret) {
		pr_err("%s: register failed, ret:%d\n", __func__, ret);
		goto register_fail;
	}

	ret = sysfs_create_group(&sensor_input_info.dev.kobj, &sensor_node);
	if (ret) {
		pr_err("sysfs_create_group error ret =%d\n", ret);
		goto sysfs_create_fail;
	}

	sensor_delay_init();

	get_cali_fool_info();

	get_acc_gravity_direction();

	get_product_id();
	return 0;
sysfs_create_fail:
	platform_device_unregister(&sensor_input_info);

register_fail:
	sensors_unregister();
	return -1;
}

module_init(sensor_scp_sysfs_init);
module_exit(sensor_scp_sysfs_exit);

MODULE_AUTHOR("Huawei Technologies Co., Ltd.");
MODULE_DESCRIPTION("Sensor SCP sysfs driver");
MODULE_LICENSE("GPL v2");
