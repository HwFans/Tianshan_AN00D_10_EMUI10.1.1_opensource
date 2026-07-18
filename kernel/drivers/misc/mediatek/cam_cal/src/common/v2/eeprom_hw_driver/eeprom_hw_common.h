#ifndef __EEPROM_HW_COMMON_H
#define __EEPROM_HW_COMMON_H

enum eeprom_i2c_addr_type {
	EEPROM_I2C_BYTE_ADDR = 1,
	EEPROM_I2C_WORD_ADDR,
	EEPROM_I2C_ADDR_MAX,
};

enum eeprom_i2c_data_type {
	EEPROM_I2C_BYTE_DATA = 1,
	EEPROM_I2C_WORD_DATA,
	EEPROM_I2C_DATA_MAX,
};

enum eeprom_i2c_operation {
	EEPROM_I2C_WRITE,
	EEPROM_I2C_READ,
	EEPROM_I2C_POLL,
};

struct eeprom_hw_i2c_reg {
	unsigned int addr;
	enum eeprom_i2c_addr_type addr_type;
	unsigned short data;
	enum eeprom_i2c_data_type data_type;
	enum eeprom_i2c_operation operation;
	unsigned short delay;
};

struct eeprom_hw_map {
	struct eeprom_hw_i2c_reg *map;
	unsigned int map_size;
};

#endif /* __EEPROM_HW_COMMON_H */
