/*
 * Copyright (C) 2015 MediaTek Inc.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

#ifndef _LENS_LIST_H

#define _LENS_LIST_H
#define DW9800AF_SetI2Cclient DW9800AF_SetI2Cclient_Main
#define DW9800AF_Ioctl DW9800AF_Ioctl_Main
#define DW9800AF_Release DW9800AF_Release_Main
#define DW9800AF_GetFileName DW9800AF_GetFileName_Main
extern int DW9800AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient,
				 spinlock_t *pAF_SpinLock, int *pAF_Opened);
extern long DW9800AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command,
			   unsigned long a_u4Param);
extern int DW9800AF_Release(struct inode *a_pstInode, struct file *a_pstFile);
extern int DW9800AF_GetFileName(unsigned char *pFileName);
extern struct regulator *regulator_get_regVCAMAF(void);
#define CN3928AF_SetI2Cclient CN3928AF_SetI2Cclient_Main
#define CN3928AF_Ioctl CN3928AF_Ioctl_Main
#define CN3928AF_Release CN3928AF_Release_Main
#define CN3928AF_GetFileName CN3928AF_GetFileName_Main
extern int CN3928AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient,
				 spinlock_t *pAF_SpinLock, int *pAF_Opened);
extern long CN3928AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command,
			   unsigned long a_u4Param);
extern int CN3928AF_Release(struct inode *a_pstInode, struct file *a_pstFile);
extern int CN3928AF_GetFileName(unsigned char *pFileName);

#define GT9764AF_SetI2Cclient GT9764AF_SetI2Cclient_Main
#define GT9764AF_Ioctl GT9764AF_Ioctl_Main
#define GT9764AF_Release GT9764AF_Release_Main
#define GT9764AF_GetFileName GT9764AF_GetFileName_Main
extern int GT9764AF_SetI2Cclient(struct i2c_client *pstAF_I2Cclient,
				 spinlock_t *pAF_SpinLock, int *pAF_Opened);
extern long GT9764AF_Ioctl(struct file *a_pstFile, unsigned int a_u4Command,
			   unsigned long a_u4Param);
extern int GT9764AF_Release(struct inode *a_pstInode, struct file *a_pstFile);
extern int GT9764AF_GetFileName(unsigned char *pFileName);

#endif

