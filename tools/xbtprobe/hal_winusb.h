/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef XBT_HAL_WINUSB_H
#define XBT_HAL_WINUSB_H

#include <stdio.h>
#include <windows.h>
#include <winusb.h>
#include "../../core/xbt_hal.h"

struct winusb_dev {
	HANDLE file;
	WINUSB_INTERFACE_HANDLE usb;
	char path[1024];
	FILE *logfile;
};

/*
 * Cerca il dispositivo VID/PID tra le interfacce GUID_DEVINTERFACE_USB_DEVICE.
 * Ritorna 0 se aperto con WinUSB, -1 se non trovato, -2 se trovato ma WinUSB
 * non e' il driver associato (WinUsb_Initialize fallisce).
 */
int winusb_open(struct winusb_dev *dev, unsigned vid, unsigned pid, DWORD *win32err);
void winusb_close(struct winusb_dev *dev);
void winusb_make_hal(struct winusb_dev *dev, xbt_hal *hal);
void winusb_log(void *ctx, const char *fmt, ...);

#endif
