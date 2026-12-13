// SPDX-License-Identifier: GPL-2.0-only
/*
 * xbtprobe - Banco di prova Fase 1 per lo Xbox One Digital TV Tuner (045E:02D5).
 *
 * Passi (fedeli alla sequenza del driver Linux, vedi LINUX_DRIVER_ANALYSIS.md):
 *   1. GET_VERSION del bridge (a freddo e' atteso un errore)
 *   2. se freddo: download di dvb-usb-dib0700-1.20.fw + JUMPRAM + GET_VERSION
 *   3. sequenza GPIO di xbox_one_attach() (alimentazione FE + reset demod)
 *   4. identificazione MN88472 (I2C 0x1C reg 0xFF == 0x02), poi sleep come mn88472_probe()
 *   5. identificazione TDA18250 (I2C 0x60 reg 0x00..0x02)
 * Non sintonizza e non avvia lo streaming.
 *
 * Uso: xbtprobe.exe [percorso\dvb-usb-dib0700-1.20.fw]
 *      (default: il file firmware nella stessa cartella dell'eseguibile)
 * Log: xbtprobe-log.txt nella stessa cartella dell'eseguibile.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <winusb.h>
#include "hal_winusb.h"
#include "../../core/dib0700.h"
#include "../../core/dib0700_fw.h"
#include "../../core/chipid.h"

#define XBTPROBE_VERSION "0.1.0"

static struct winusb_dev g_dev;
#define LOG(...) winusb_log(&g_dev, __VA_ARGS__)

static void exe_dir(char *out, size_t n)
{
	char *p;
	DWORD len = GetModuleFileNameA(NULL, out, (DWORD)n);

	if (len == 0 || len >= n) {
		strcpy(out, ".");
		return;
	}
	p = strrchr(out, '\\');
	if (p)
		*p = 0;
}

static void wait_if_double_clicked(void)
{
	DWORD pids[4];

	if (GetConsoleProcessList(pids, 4) <= 1) {
		printf("\nPremi Invio per chiudere...");
		(void)getchar();
	}
}

static uint8_t *load_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *buf;
	long sz;

	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (sz <= 0 || sz > 1024 * 1024) {
		fclose(f);
		return NULL;
	}
	buf = malloc((size_t)sz);
	if (buf && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	*size = (size_t)sz;
	return buf;
}

static void print_usb_info(void)
{
	USB_INTERFACE_DESCRIPTOR ifd;
	WINUSB_PIPE_INFORMATION pi;
	UCHAR speed = 0;
	ULONG len = sizeof(speed);
	UCHAR p;

	if (WinUsb_QueryDeviceInformation(g_dev.usb, DEVICE_SPEED, &len, &speed))
		LOG("  Velocita' (WinUSB): %u (%s)\n", speed,
		    speed == HighSpeed ? "High-Speed" : speed == FullSpeed ? "Full-Speed" : "altro");
	if (WinUsb_QueryInterfaceSettings(g_dev.usb, 0, &ifd)) {
		LOG("  Interfaccia %u alt %u: classe 0x%02X, %u endpoint\n", ifd.bInterfaceNumber,
		    ifd.bAlternateSetting, ifd.bInterfaceClass, ifd.bNumEndpoints);
		for (p = 0; p < ifd.bNumEndpoints; p++)
			if (WinUsb_QueryPipe(g_dev.usb, 0, p, &pi))
				LOG("    pipe %u: EP 0x%02X tipo %d maxpkt %u\n", p, pi.PipeId,
				    (int)pi.PipeType, pi.MaximumPacketSize);
	}
}

int main(int argc, char **argv)
{
	char dir[MAX_PATH], logpath[MAX_PATH + 32], fwpath[MAX_PATH + 64];
	xbt_hal hal;
	struct dib0700_version ver;
	DWORD werr;
	int ret, rc, cold, step_ok[6] = { 0 };
	const char *step_name[6] = { "", "GET_VERSION / stato", "Firmware bridge", "GPIO",
				     "MN88472", "TDA18250" };

	exe_dir(dir, sizeof(dir));
	snprintf(logpath, sizeof(logpath), "%s\\xbtprobe-log.txt", dir);
	g_dev.logfile = fopen(logpath, "w");
	if (argc > 1)
		snprintf(fwpath, sizeof(fwpath), "%s", argv[1]);
	else
		snprintf(fwpath, sizeof(fwpath), "%s\\%s", dir, DIB0700_FW_NAME);

	LOG("===== xbtprobe %s - Fase 1 (Xbox One Digital TV Tuner 045E:02D5) =====\n", XBTPROBE_VERSION);
	{
		SYSTEMTIME st;
		GetLocalTime(&st);
		LOG("Data: %04u-%02u-%02u %02u:%02u:%02u\n", st.wYear, st.wMonth, st.wDay,
		    st.wHour, st.wMinute, st.wSecond);
	}

	/* --- apertura --- */
	rc = winusb_open(&g_dev, 0x045E, 0x02D5, &werr);
	if (rc == -1) {
		LOG("\nERRORE: dispositivo 045E:02D5 non trovato (Win32 %lu).\n"
		    "Il tuner e' collegato? E' associato a WinUSB? (vedi tools/xbtprobe/README.md)\n",
		    (unsigned long)werr);
		goto out_fail;
	}
	if (rc == -2) {
		LOG("\nERRORE: dispositivo trovato ma non apribile con WinUSB (Win32 %lu).\n"
		    "Percorso: %s\n"
		    "Probabilmente il driver associato non e' WinUSB: seguire tools/xbtprobe/README.md.\n",
		    (unsigned long)werr, g_dev.path);
		goto out_fail;
	}
	LOG("Dispositivo aperto: %s\n", g_dev.path);
	print_usb_info();
	winusb_make_hal(&g_dev, &hal);

	/* --- passo 1: GET_VERSION --- */
	LOG("\n[1] GET_VERSION (a freddo e' atteso un errore)\n");
	ret = dib0700_get_version(&hal, &ver);
	cold = ret != 0;
	if (cold) {
		LOG("    nessuna risposta valida (%d: %s) -> dispositivo FREDDO, serve il firmware\n",
		    ret, xbt_strerror(ret));
	} else {
		LOG("    risposta: hw=0x%08X rom=0x%08X ram(fw)=0x%08X tipo=0x%08X -> dispositivo CALDO\n",
		    ver.hw, ver.rom, ver.ram, ver.type);
	}
	step_ok[1] = 1;

	/* --- passo 2: firmware --- */
	LOG("\n[2] Firmware del bridge\n");
	if (!cold) {
		LOG("    gia' in esecuzione: download saltato (per ripartire da freddo, scollegare e ricollegare)\n");
		step_ok[2] = 1;
	} else {
		size_t sz = 0;
		uint8_t *fw = load_file(fwpath, &sz);
		int n;

		if (!fw) {
			LOG("    ERRORE: impossibile leggere '%s'\n", fwpath);
			goto summary;
		}
		LOG("    file: %s (%u byte%s)\n", fwpath, (unsigned)sz,
		    sz == DIB0700_FW_EXPECTED_SIZE ? "" : " - ATTENZIONE: dimensione inattesa");
		n = dib0700_fw_validate(fw, sz);
		if (n < 0) {
			LOG("    ERRORE: file firmware non valido (%d)\n", n);
			free(fw);
			goto summary;
		}
		LOG("    %d record validi, invio su EP 0x01...\n", n);
		ret = dib0700_fw_download(&hal, fw, sz);
		free(fw);
		if (ret) {
			LOG("    ERRORE download: %d (%s)\n", ret, xbt_strerror(ret));
			goto summary;
		}
		ret = dib0700_get_version(&hal, &ver);
		if (ret) {
			LOG("    ERRORE: GET_VERSION dopo il firmware: %d (%s)\n", ret, xbt_strerror(ret));
			goto summary;
		}
		LOG("    firmware avviato: hw=0x%08X rom=0x%08X ram(fw)=0x%08X tipo=0x%08X\n",
		    ver.hw, ver.rom, ver.ram, ver.type);
		step_ok[2] = 1;
	}
	LOG("    fw_version %s 0x10201 -> SET_USB_XFER_LEN %s\n",
	    ver.ram >= 0x10201 ? ">=" : "<", ver.ram >= 0x10201 ? "supportato" : "NON supportato");

	/* --- passo 3: GPIO --- */
	LOG("\n[3] GPIO: alimentazione front-end (GPIO6) e reset demodulatore (GPIO10)\n");
	ret = xbt_xbox_power_on_reset(&hal);
	if (ret) {
		LOG("    ERRORE: %d (%s)\n", ret, xbt_strerror(ret));
		goto summary;
	}
	LOG("    ok\n");
	step_ok[3] = 1;

	/* --- passo 4: MN88472 --- */
	LOG("\n[4] Demodulatore MN88472 (I2C 0x18/0x1A/0x1C)\n");
	{
		uint8_t id = 0, f5 = 0;

		ret = mn88472_identify(&hal, &id);
		LOG("    chip id (0x1C reg 0xFF) = 0x%02X -> %s\n", id,
		    ret == 0 ? "MN88472 riconosciuto" : xbt_strerror(ret));
		if (ret == 0) {
			if (xbt_i2c_read_regs(&hal, MN88472_I2C_BANK0, 0xF5, &f5, 1) == 0)
				LOG("    stato firmware demod (0x18 reg 0xF5) = 0x%02X (%s)\n", f5,
				    (f5 & 1) ? "fermo: firmware da caricare" : "in esecuzione");
			ret = mn88472_enter_sleep(&hal);
			LOG("    sleep (0x1C reg 0x05 = 0x3E): %s\n", ret == 0 ? "ok" : xbt_strerror(ret));
			step_ok[4] = 1;
		}
	}

	/* --- passo 5: TDA18250 --- */
	LOG("\n[5] Tuner TDA18250 (I2C 0x60)\n");
	{
		struct tda18250_id tid;

		memset(&tid, 0, sizeof(tid));
		ret = tda18250_identify(&hal, &tid);
		LOG("    ID = %02X %02X %02X -> ", tid.raw[0], tid.raw[1], tid.raw[2]);
		if (ret == 0) {
			LOG("NXP TDA18250%cHN/%s riconosciuto\n", tid.variant, tid.is_slave ? "S" : "M");
			step_ok[5] = 1;
		} else {
			LOG("%s\n", xbt_strerror(ret));
		}
	}

summary:
	LOG("\n===== Riepilogo =====\n");
	{
		int i, all = 1;
		for (i = 1; i <= 5; i++) {
			LOG("  %-22s %s\n", step_name[i], step_ok[i] ? "OK" : "FALLITO / non eseguito");
			all &= step_ok[i];
		}
		LOG("\nRisultato: %s\n", all ? "TUTTI I PASSI OK" : "ALCUNI PASSI NON RIUSCITI");
		LOG("Log salvato in: %s\n", logpath);
		winusb_close(&g_dev);
		if (g_dev.logfile)
			fclose(g_dev.logfile);
		wait_if_double_clicked();
		return all ? 0 : 1;
	}

out_fail:
	LOG("Log salvato in: %s\n", logpath);
	if (g_dev.logfile)
		fclose(g_dev.logfile);
	wait_if_double_clicked();
	return 2;
}
