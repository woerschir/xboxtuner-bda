// SPDX-License-Identifier: GPL-2.0-only
/*
 * hal_winusb.c - Implementazione dell'HAL con WinUSB (user mode).
 * Richiede che il dispositivo sia associato a WinUSB (winusb.sys).
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <windows.h>
#include <setupapi.h>
#include <winusb.h>
#include "hal_winusb.h"

/* GUID_DEVINTERFACE_USB_DEVICE {A5DCBF10-6530-11D2-901F-00C04FB951ED}:
 * registrato dall'hub per ogni dispositivo USB, indipendente dall'INF. */
static const GUID XBT_GUID_USB_DEVICE =
	{ 0xA5DCBF10, 0x6530, 0x11D2, { 0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED } };

void winusb_log(void *ctx, const char *fmt, ...)
{
	struct winusb_dev *dev = ctx;
	va_list ap;

	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	if (dev && dev->logfile) {
		va_start(ap, fmt);
		vfprintf(dev->logfile, fmt, ap);
		va_end(ap);
		fflush(dev->logfile);
	}
}

static int ctrl(void *ctx, uint8_t type, uint8_t req, uint16_t value,
		uint16_t index, uint8_t *data, uint16_t len)
{
	struct winusb_dev *dev = ctx;
	WINUSB_SETUP_PACKET sp;
	ULONG done = 0;

	sp.RequestType = type;
	sp.Request = req;
	sp.Value = value;
	sp.Index = index;
	sp.Length = len;
	if (!WinUsb_ControlTransfer(dev->usb, sp, data, len, &done, NULL)) {
		DWORD e = GetLastError();
		winusb_log(dev, "    [USB] control 0x%02X req 0x%02X val 0x%04X idx 0x%04X len %u: errore Win32 %lu\n",
			   type, req, value, index, len, (unsigned long)e);
		return XBT_EIO;
	}
	return (int)done;
}

static int ctrl_out(void *ctx, uint8_t req, uint16_t value, uint16_t index,
		    const uint8_t *data, uint16_t len)
{
	uint8_t buf[512];

	if (len > sizeof(buf))
		return XBT_EINVAL;
	memcpy(buf, data, len);
	return ctrl(ctx, 0x40, req, value, index, buf, len);  /* vendor, host->device */
}

static int ctrl_in(void *ctx, uint8_t req, uint16_t value, uint16_t index,
		   uint8_t *data, uint16_t len)
{
	return ctrl(ctx, 0xC0, req, value, index, data, len);  /* vendor, device->host */
}

static int bulk_out(void *ctx, uint8_t ep, const uint8_t *data, uint32_t len)
{
	struct winusb_dev *dev = ctx;
	ULONG done = 0;

	if (!WinUsb_WritePipe(dev->usb, ep, (PUCHAR)data, len, &done, NULL)) {
		DWORD e = GetLastError();
		winusb_log(dev, "    [USB] bulk OUT 0x%02X len %lu: errore Win32 %lu\n",
			   ep, (unsigned long)len, (unsigned long)e);
		return XBT_EIO;
	}
	return (int)done;
}

static void delay_ms(void *ctx, unsigned int ms)
{
	(void)ctx;
	Sleep(ms);
}

void winusb_make_hal(struct winusb_dev *dev, xbt_hal *hal)
{
	memset(hal, 0, sizeof(*hal));
	hal->ctx = dev;
	hal->ctrl_out = ctrl_out;
	hal->ctrl_in = ctrl_in;
	hal->bulk_out = bulk_out;
	hal->delay_ms = delay_ms;
	hal->log = winusb_log;
}

int winusb_open(struct winusb_dev *dev, unsigned vid, unsigned pid, DWORD *win32err)
{
	HDEVINFO set;
	SP_DEVICE_INTERFACE_DATA ifd;
	DWORD i, need;
	char want[32];
	int found = -1;

	*win32err = 0;
	snprintf(want, sizeof(want), "vid_%04x&pid_%04x", vid, pid);
	set = SetupDiGetClassDevsA(&XBT_GUID_USB_DEVICE, NULL, NULL,
				   DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
	if (set == INVALID_HANDLE_VALUE) {
		*win32err = GetLastError();
		return -1;
	}
	ifd.cbSize = sizeof(ifd);
	for (i = 0; SetupDiEnumDeviceInterfaces(set, NULL, &XBT_GUID_USB_DEVICE, i, &ifd); i++) {
		SP_DEVICE_INTERFACE_DETAIL_DATA_A *det;
		char lower[1024];
		size_t k;

		need = 0;
		SetupDiGetDeviceInterfaceDetailA(set, &ifd, NULL, 0, &need, NULL);
		if (need == 0 || need > 4096)
			continue;
		det = (SP_DEVICE_INTERFACE_DETAIL_DATA_A *)malloc(need);
		if (!det)
			continue;
		det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
		if (!SetupDiGetDeviceInterfaceDetailA(set, &ifd, det, need, NULL, NULL)) {
			free(det);
			continue;
		}
		for (k = 0; det->DevicePath[k] && k < sizeof(lower) - 1; k++)
			lower[k] = (char)tolower((unsigned char)det->DevicePath[k]);
		lower[k] = 0;
		if (strstr(lower, want)) {
			strncpy(dev->path, det->DevicePath, sizeof(dev->path) - 1);
			free(det);
			found = 0;
			break;
		}
		free(det);
	}
	SetupDiDestroyDeviceInfoList(set);
	if (found)
		return -1;

	dev->file = CreateFileA(dev->path, GENERIC_READ | GENERIC_WRITE,
				FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
				FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, NULL);
	if (dev->file == INVALID_HANDLE_VALUE) {
		*win32err = GetLastError();
		return -2;
	}
	if (!WinUsb_Initialize(dev->file, &dev->usb)) {
		*win32err = GetLastError();
		CloseHandle(dev->file);
		dev->file = INVALID_HANDLE_VALUE;
		return -2;
	}
	{
		/* Timeout come Linux: 5 s su EP0, 1 s su bulk OUT 0x01 */
		ULONG t = 5000;
		WinUsb_SetPipePolicy(dev->usb, 0x00, PIPE_TRANSFER_TIMEOUT, sizeof(t), &t);
		t = 1000;
		WinUsb_SetPipePolicy(dev->usb, 0x01, PIPE_TRANSFER_TIMEOUT, sizeof(t), &t);
	}
	return 0;
}

void winusb_close(struct winusb_dev *dev)
{
	if (dev->usb) {
		WinUsb_Free(dev->usb);
		dev->usb = NULL;
	}
	if (dev->file && dev->file != INVALID_HANDLE_VALUE) {
		CloseHandle(dev->file);
		dev->file = INVALID_HANDLE_VALUE;
	}
}
