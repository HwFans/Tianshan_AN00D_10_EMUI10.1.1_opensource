#include "eeprom_hw_driver.h"
#include <linux/delay.h>
#include "eeprom_hw_map.h"
#define LOG_DBG_ENABLE 0
#define LOG_DBG(fmt, args...) \
	do { \
	if (LOG_DBG_ENABLE) \
		pr_info("%s %d " \
		fmt, __func__, __LINE__, ##args); \
	} while (0)

static int eeprom_hw_i2c_process(struct i2c_client *client,
	struct eeprom_hw_i2c_reg *map, unsigned char *data, unsigned int size)
{
	int rc = 0;
	enum eeprom_i2c_operation operation = map->operation;

	switch (operation) {
	case EEPROM_I2C_READ:
		rc = eeprom_i2c_read_seq(client, map->addr, data,
			map->data, map->addr_type);
	break;
	case EEPROM_I2C_WRITE:
		rc = eeprom_i2c_write(client, map->addr, map->data,
			map->addr_type, map->data_type);
	break;
	default:
		pr_err("%s, %d: Invalid operations: %d\n", __func__,
			__LINE__, operation);
		rc = -1;
	break;
	}
	if (rc < 0) {
		pr_err("%s, %d: operation %d failed\n", __func__, __LINE__,
			operation);
		return rc;
	}

	if (map->delay > 0)
		msleep(map->delay);

	return rc;
}

void eeprom_hw_driver_dump_data(unsigned char *data, unsigned int size)
{
	unsigned int i;

	if (!data) {
		pr_err("%s,%d: Null ptr\n", __func__, __LINE__);
		return;
	}
	LOG_DBG("begin dump\n");
	for (i = 0; i < size; ++i)
		LOG_DBG("0x%x\n", data[i]);
	LOG_DBG("end dump\n");
}

int eeprom_hw_get_data(struct i2c_client *client,
				struct stCAM_CAL_LIST_STRUCT *list,
				unsigned int addr,
				unsigned char *data,
				unsigned int size)
{
	int rc;
	int i = 0;
	int tmp_size = size;
	struct eeprom_hw_map *map_table = NULL;
	struct eeprom_hw_i2c_reg *map = NULL;
	unsigned char *buf = data;

	pr_info("%s, %d: Enter\n", __func__, __LINE__);
	if (!client || !list || !data || size == 0) {
		pr_err("%s, %d: NULL ptr\n", __func__, __LINE__);
		return -1;
	}

	if (!list->getMap) {
		pr_err("no map ops\n");
		return -1;
	}

	rc = list->getMap(list->sensorID, &map_table);
	if (rc < 0) {
		pr_err("get map failed\n");
		return -1;
	}

	for (i = 0; i < map_table->map_size; ++i) {
		map = &map_table->map[i];
		if (map->operation == EEPROM_I2C_READ) {
			if (tmp_size < map->data) {
				pr_err("size err: %s,%d: read size: %d, block size:%d\n",
					__func__, __LINE__,
					tmp_size, map->data);
				return -1;
			}
		}
		LOG_DBG("read size: %d, block size: %d\n", tmp_size, map->data);
		rc = eeprom_hw_i2c_process(client, map, buf, tmp_size);
		if (rc < 0) {
			pr_err("%s,%d: index: %d error\n", __func__,
				__LINE__, i);
			return rc;
		}
		if (map->operation == EEPROM_I2C_READ) {
			tmp_size -= map->data;
			buf += map->data;
		}
	}
	eeprom_hw_driver_dump_data(data, size);
	pr_info("%s,%d: total size: %d, read size: %d\n", __func__, __LINE__,
		size, tmp_size);
	/* return read out size*/
	return size - tmp_size;
}
