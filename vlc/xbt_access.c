// SPDX-License-Identifier: GPL-2.0-only
/*
 * xbt_access.c - Modulo di accesso per VLC 3.0 (Windows):
 * Xbox One Digital TV Tuner (Microsoft, USB 045E:02D5) tramite WinUSB, senza BDA.
 *
 * Integrazione con "Apri dispositivo di acquisizione -> TV - digitale":
 * la finestra Qt di VLC 3.0 (modules/gui/qt/components/open_panels.cpp,
 * CaptureOpenPanel::updateMRL, caso DTV_DEVICE) genera
 *     dvb-t://frequency=<Hz>:bandwidth=<MHz>   oppure   dvb-t2://...
 * e VLC cerca un modulo "access" con quel nome (src/input/access.c,
 * module_need(..., strict=true)). I candidati sono ordinati per punteggio
 * (src/modules/bank.c, module_list_cap): questo modulo ha punteggio 10, il
 * modulo BDA integrato "dtv" ha 0, quindi viene provato prima. Se la chiavetta
 * non c'e' (o non e' su WinUSB), Open fallisce e VLC passa a "dtv" come prima.
 *
 * Indirizzi accettati:
 *     dvb-t://frequency=610000000:bandwidth=8
 *     dvb-t2://frequency=626000000:bandwidth=8:plp-id=0
 *     xbt://610            (MHz, sistema automatico)
 */
#define MODULE_STRING "xboxtuner"
#define __PLUGIN__

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>   /* struct pollfd, richiesto da vlc_threads.h */
#include <windows.h>
#include <winusb.h>

/* Normalmente forniti da config.h/vlc_fixups.h nella build di VLC. */
int poll(struct pollfd *, unsigned, int);   /* solo dichiarata: vlc_poll non e' usata */
#define N_(str) (str)
#define _(str) vlc_gettext(str)

#include <vlc_common.h>
#include <vlc_plugin.h>
#include <vlc_access.h>
#include <vlc_block.h>
#include <vlc_dialog.h>

#include "../tools/xbtprobe/hal_winusb.h"
#include "../core/dib0700.h"
#include "../core/dib0700_fw.h"
#include "../core/chipid.h"
#include "../core/frontend.h"
#include "../core/mn88472.h"
#include "../core/tda18250.h"
#include "../core/sha256.h"

#define XBT_VLC_VERSION "0.2.0"

/*
 * Letture USB: 32 trasferimenti da 56 KB sempre in coda (circa 1,8 MB, oltre
 * mezzo secondo a 30 Mbit/s), rimessi in coda da un thread dedicato. Prima
 * (0.1.0) le letture le faceva il thread di input di VLC: se il demux tardava,
 * la coda USB si svuotava e il bridge perdeva dati (blocchi e ripartenze).
 */
#define STREAM_BUFSIZE  (3584u * 16u)  /* multiplo di 512 e di 3584 (Linux) */
#define STREAM_NBUFS    32
#define QUEUE_MAX       (32u << 20)    /* coda verso VLC: 32 MB, circa 8 s */
#define PTS_DELAY_MIN   1000           /* ms: cache minima consigliata per la TV */
#define LOCK_TIMEOUT_T   2500          /* ms, verificati in Fase 1 */
#define LOCK_TIMEOUT_T2  4000

static int  Open(vlc_object_t *);
static void Close(vlc_object_t *);

#define FWDIR_TEXT N_("Cartella dei firmware")
#define FWDIR_LONGTEXT N_("Cartella con dvb-usb-dib0700-1.20.fw e dvb-demod-mn88472-02.fw. " \
	"Vuota: la cartella del plugin.")
#define SYS_TEXT N_("Sistema di trasmissione")
#define SYS_LONGTEXT N_("auto: prova quello scelto nella finestra, poi l'altro (DVB-T/DVB-T2).")

static const char *const sys_values[] = { "auto", "dvb-t", "dvb-t2" };
static const char *const sys_names[] = { N_("Automatico"), "DVB-T", "DVB-T2" };

vlc_module_begin()
	set_shortname(N_("Xbox One TV Tuner"))
	set_description(N_("Xbox One Digital TV Tuner (USB 045E:02D5) via WinUSB"))
	set_category(CAT_INPUT)
	set_subcategory(SUBCAT_INPUT_ACCESS)
	set_capability("access", 10)
	set_callbacks(Open, Close)
	add_shortcut("xbt", "dvb-t", "dvb-t2", "terrestrial", "dvb", "dtv", "tv", "dvbt")
	add_directory("xbt-fw-dir", NULL, FWDIR_TEXT, FWDIR_LONGTEXT, true)
	add_string("xbt-system", "auto", SYS_TEXT, SYS_LONGTEXT, false)
		change_string_list(sys_values, sys_names)
vlc_module_end()

/* Firmware del demodulatore riconosciuti (non ridistribuiti), come xbtprobe. */
static const struct {
	size_t size;
	const char *sha256;
} known_demod_fw[] = {
	{ 2005, "7c5f7cd2675d0c69cae61bc4f0a442d9a0f7907fdc16fbd4c2ca34ab6c8cb94e" },
	{ 2012, "7be4b8304b5fbf5330b7565b82a7bbc16c46850278782c639643056c2e9c6196" },
};

struct access_sys_t {
	struct winusb_dev dev;
	xbt_hal hal;
	struct mn88472 demod;
	struct tda18250 tuner;
	struct xbt_frontend fe;
	struct winusb_stream stream;
	int fe_on, streaming;
	enum xbt_delsys delsys;
	uint64_t bytes;
	/* thread di lettura USB e coda verso Block() */
	HANDLE thread, data_ev;
	CRITICAL_SECTION lock;
	volatile LONG stop;
	block_t *head, **tail;
	size_t queued, queued_peak;
	uint64_t dropped;
	unsigned drop_events;
	int rx_failed;
	DWORD rx_err;
	mtime_t last_signal;
	struct xbt_fe_status st;
};

/* ----------------------------------------------------------------- log */

static stream_t *g_log_obj;   /* solo per il log del nucleo durante Open/Close */

static void hal_log_vlc(void *ctx, const char *fmt, ...)
{
	char line[512];
	size_t n;
	va_list ap;

	(void)ctx;
	if (!g_log_obj)
		return;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	n = strlen(line);
	while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
		line[--n] = 0;
	msg_Dbg(g_log_obj, "%s", line);
}

/* ---------------------------------------------------------- firmware */

static void plugin_dir(char *out, size_t n)
{
	HMODULE self = NULL;
	char *p;

	out[0] = 0;
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
				GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				(LPCSTR)(void *)plugin_dir, &self))
		return;
	if (!GetModuleFileNameA(self, out, (DWORD)n))
		return;
	p = strrchr(out, '\\');
	if (p)
		*p = 0;
}

static uint8_t *load_file(const char *path, size_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *buf = NULL;
	long len;

	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len <= 1 << 20 &&
	    fseek(f, 0, SEEK_SET) == 0) {
		buf = malloc((size_t)len);
		if (buf && fread(buf, 1, (size_t)len, f) != (size_t)len) {
			free(buf);
			buf = NULL;
		}
		*size = (size_t)len;
	}
	fclose(f);
	return buf;
}

static uint8_t *load_fw(stream_t *access, const char *name, size_t *size)
{
	char dir[MAX_PATH], path[MAX_PATH + 64];
	char *opt = var_InheritString(access, "xbt-fw-dir");
	uint8_t *fw;

	if (opt && *opt)
		snprintf(dir, sizeof(dir), "%s", opt);
	else
		plugin_dir(dir, sizeof(dir));
	free(opt);
	snprintf(path, sizeof(path), "%s\\%s", dir, name);
	fw = load_file(path, size);
	if (!fw)
		msg_Err(access, "firmware mancante: %s", path);
	return fw;
}

/* ------------------------------------------------------------- hardware */

static int bridge_up(stream_t *access, access_sys_t *sys)
{
	struct dib0700_version ver;
	uint8_t *fw;
	size_t sz = 0;
	int ret, n;

	if (dib0700_get_version(&sys->hal, &ver) == 0) {
		msg_Dbg(access, "DiB0700: firmware gia' in esecuzione (0x%08X)", ver.ram);
		return 0;
	}
	fw = load_fw(access, DIB0700_FW_NAME, &sz);
	if (!fw)
		return -1;
	n = dib0700_fw_validate(fw, sz);
	ret = n < 0 ? n : dib0700_fw_download(&sys->hal, fw, sz);
	free(fw);
	if (ret || dib0700_get_version(&sys->hal, &ver)) {
		msg_Err(access, "DiB0700: caricamento firmware fallito (%d)", ret);
		return -1;
	}
	msg_Dbg(access, "DiB0700: firmware avviato (0x%08X)", ver.ram);
	return 0;
}

static uint8_t *load_demod_fw(stream_t *access, size_t *sz)
{
	uint8_t d[32], *fw = load_fw(access, MN88472_FW_NAME, sz);
	size_t i;

	if (!fw)
		return NULL;
	xbt_sha256(fw, *sz, d);
	for (i = 0; i < sizeof(known_demod_fw) / sizeof(known_demod_fw[0]); i++)
		if (*sz == known_demod_fw[i].size && xbt_sha256_matches(d, known_demod_fw[i].sha256))
			return fw;
	msg_Err(access, "%s non riconosciuto (SHA-256 diverso dalle versioni note)",
		MN88472_FW_NAME);
	free(fw);
	return NULL;
}

/* Come device_up() di xbtprobe: bridge, GPIO, identificazione, init front-end. */
static int device_up(stream_t *access, access_sys_t *sys)
{
	struct tda18250_id tid;
	uint8_t id = 0, *fw;
	size_t fwsz = 0;
	int ret, loaded = 0;

	if (bridge_up(access, sys))
		return -1;
	if ((ret = xbt_xbox_power_on_reset(&sys->hal)) ||
	    (ret = mn88472_identify(&sys->hal, &id))) {
		msg_Err(access, "MN88472 non risponde: %d (%s)", ret, xbt_strerror(ret));
		return -1;
	}
	memset(&tid, 0, sizeof(tid));
	if ((ret = tda18250_identify(&sys->hal, &tid))) {
		msg_Err(access, "TDA18250 non risponde: %d (%s)", ret, xbt_strerror(ret));
		return -1;
	}
	mn88472_setup_xbox(&sys->demod, &sys->hal);
	tda18250_setup_xbox(&sys->tuner, &sys->hal);
	sys->fe.hal = &sys->hal;
	sys->fe.demod = &sys->demod;
	sys->fe.tuner = &sys->tuner;
	if ((ret = mn88472_enter_sleep(&sys->hal)) || (ret = tda18250_probe(&sys->tuner))) {
		msg_Err(access, "probe fallito: %d (%s)", ret, xbt_strerror(ret));
		return -1;
	}
	sys->fe_on = 1;
	fw = load_demod_fw(access, &fwsz);
	if (!fw)
		return -2;
	ret = xbt_fe_init(&sys->fe, fw, fwsz, &loaded);
	free(fw);
	if (ret) {
		msg_Err(access, "inizializzazione front-end fallita: %d (%s)", ret, xbt_strerror(ret));
		return -1;
	}
	msg_Dbg(access, "front-end pronto (%s)", loaded ? "firmware demod caricato" : "gia' attivo");
	return 0;
}

static int tune_wait(stream_t *access, access_sys_t *sys, uint32_t freq_hz, uint32_t bw_hz,
		     enum xbt_delsys d, uint32_t plp)
{
	struct xbt_tune t;
	mtime_t t0, limit;

	t.delsys = d;
	t.freq_hz = freq_hz;
	t.bw_hz = bw_hz;
	t.plp_id = plp;
	if (xbt_fe_tune(&sys->fe, &t))
		return -1;
	t0 = mdate();
	limit = t0 + (d == XBT_SYS_DVBT ? LOCK_TIMEOUT_T : LOCK_TIMEOUT_T2) * INT64_C(1000);
	for (;;) {
		if (xbt_fe_read_status(&sys->fe, d, &sys->st))
			return -1;
		if (sys->st.status & XBT_FE_HAS_LOCK) {
			msg_Info(access, "agganciato in %s in %"PRId64" ms",
				 d == XBT_SYS_DVBT ? "DVB-T" : "DVB-T2", (mdate() - t0) / 1000);
			return 1;
		}
		if (mdate() >= limit)
			return 0;
		Sleep(100);
	}
}

/* ------------------------------------------------------- parametri MRL */

static void parse_location(const char *loc, uint64_t *freq_hz, unsigned *bw_mhz, uint32_t *plp)
{
	const char *p = loc;

	/* xbt://610  -> MHz */
	if (*p >= '0' && *p <= '9' && !strchr(p, '=')) {
		*freq_hz = (uint64_t)(strtod(p, NULL) * 1e6 + 0.5);
		return;
	}
	while (*p) {
		size_t len;

		p += strspn(p, ":;");
		len = strcspn(p, ":;");
		if (!strncmp(p, "frequency=", 10))
			*freq_hz = strtoull(p + 10, NULL, 10);
		else if (!strncmp(p, "bandwidth=", 10))
			*bw_mhz = (unsigned)strtoul(p + 10, NULL, 10);
		else if (!strncmp(p, "plp-id=", 7))
			*plp = (uint32_t)strtoul(p + 7, NULL, 10);
		else if (!strncmp(p, "plp=", 4))
			*plp = (uint32_t)strtoul(p + 4, NULL, 10);
		p += len;
	}
}

/* ------------------------------------------------------------ streaming */

static DWORD WINAPI reader_thread(LPVOID arg)
{
	access_sys_t *sys = arg;
	const UCHAR *data;
	ULONG len;
	DWORD err;
	block_t *b;
	int r;

	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
	while (!sys->stop) {
		r = winusb_stream_next(&sys->stream, 200, &data, &len, &err);
		if (r == 0 || (r > 0 && len == 0))
			continue;
		if (r < 0) {
			EnterCriticalSection(&sys->lock);
			sys->rx_failed = 1;
			sys->rx_err = err;
			LeaveCriticalSection(&sys->lock);
			SetEvent(sys->data_ev);
			break;
		}
		/* copia subito: il buffer USB torna in coda alla prossima chiamata */
		b = block_Alloc(len);
		EnterCriticalSection(&sys->lock);
		sys->bytes += len;
		if (!b || sys->queued + len > QUEUE_MAX) {
			sys->dropped += len;   /* VLC non legge: si scarta il blocco nuovo */
			sys->drop_events++;
		} else {
			memcpy(b->p_buffer, data, len);
			*sys->tail = b;
			sys->tail = &b->p_next;
			sys->queued += len;
			if (sys->queued > sys->queued_peak)
				sys->queued_peak = sys->queued;
			b = NULL;
		}
		LeaveCriticalSection(&sys->lock);
		if (b)
			block_Release(b);
		SetEvent(sys->data_ev);
	}
	return 0;
}

/* Un blocco (un trasferimento USB) per chiamata; attende al massimo 100 ms. */
static block_t *Block(stream_t *access, bool *eof)
{
	access_sys_t *sys = access->p_sys;
	block_t *b = NULL;
	unsigned drops;
	int failed, pass;
	DWORD err = 0;

	*eof = false;
	for (pass = 0; pass < 2 && !b; pass++) {
		if (pass)
			WaitForSingleObject(sys->data_ev, 100);
		EnterCriticalSection(&sys->lock);
		b = sys->head;
		if (b) {
			sys->head = b->p_next;
			if (!sys->head)
				sys->tail = &sys->head;
			b->p_next = NULL;
			sys->queued -= b->i_buffer;
		}
		failed = sys->rx_failed;
		err = sys->rx_err;
		drops = sys->drop_events;
		sys->drop_events = 0;
		LeaveCriticalSection(&sys->lock);
		if (drops)
			msg_Warn(access, "coda piena: %u blocchi scartati (VLC troppo lento a leggere)",
				 drops);
		if (!b && failed) {
			msg_Err(access, "lettura TS fallita (Win32 %lu): dispositivo scollegato?",
				(unsigned long)err);
			*eof = true;
			return NULL;
		}
	}
	return b;   /* NULL senza eof: VLC richiama */
}

static int Control(stream_t *access, int query, va_list args)
{
	access_sys_t *sys = access->p_sys;

	switch (query) {
	case STREAM_CAN_SEEK:
	case STREAM_CAN_FASTSEEK:
	case STREAM_CAN_PAUSE:
	case STREAM_CAN_CONTROL_PACE:
		*va_arg(args, bool *) = false;
		return VLC_SUCCESS;
	case STREAM_GET_PTS_DELAY: {
		/* almeno PTS_DELAY_MIN: con la cache "live" predefinita (300 ms) il
		 * jitter del flusso DVB puo' svuotare i buffer di VLC */
		int64_t ms = var_InheritInteger(access, "live-caching");
		if (ms < PTS_DELAY_MIN)
			ms = PTS_DELAY_MIN;
		*va_arg(args, int64_t *) = ms * INT64_C(1000);
		return VLC_SUCCESS;
	}
	case STREAM_GET_SIGNAL: {
		double *quality = va_arg(args, double *);
		double *strength = va_arg(args, double *);
		mtime_t now = mdate();

		/* al massimo una lettura I2C al secondo */
		if (now - sys->last_signal >= CLOCK_FREQ) {
			if (xbt_fe_read_status(&sys->fe, sys->delsys, &sys->st))
				return VLC_EGENERIC;
			sys->last_signal = now;
		}
		*strength = sys->st.strength_valid ? sys->st.strength / 65535.0 : 0.0;
		*quality = 0.0;
		if (sys->st.cnr_valid) {
			/* stessa scala del driver BDA: 10 dB -> 0.2, 30 dB -> 1.0 */
			double db = xbt_cnr_millidb(sys->delsys, sys->st.cnr_raw,
						    sys->st.cnr_miso) / 1000.0;
			*quality = db <= 10.0 ? 0.2 : db >= 30.0 ? 1.0 : 0.2 + (db - 10.0) * 0.04;
		}
		if (!(sys->st.status & XBT_FE_HAS_LOCK))
			*quality = 0.0;
		return VLC_SUCCESS;
	}
	default:
		return VLC_EGENERIC;
	}
}

/* ------------------------------------------------------- open / close */

static void stop_reader(access_sys_t *sys)
{
	if (sys->thread) {
		InterlockedExchange(&sys->stop, 1);
		WaitForSingleObject(sys->thread, INFINITE);
		CloseHandle(sys->thread);
		sys->thread = NULL;
	}
	if (sys->head)
		block_ChainRelease(sys->head);
	sys->head = NULL;
	sys->tail = &sys->head;
	sys->queued = 0;
}

static void shutdown_device(access_sys_t *sys)
{
	stop_reader(sys);
	if (sys->streaming) {
		winusb_stream_stop(&sys->stream);
		dib0700_enable_video(&sys->hal, 0);
		sys->streaming = 0;
	}
	if (sys->dev.usb) {
		if (sys->fe_on)
			xbt_fe_sleep(&sys->fe);
		sys->fe_on = 0;
		winusb_close(&sys->dev);
	}
}

static int Open(vlc_object_t *obj)
{
	stream_t *access = (stream_t *)obj;
	access_sys_t *sys;
	uint64_t freq_hz = 0;
	unsigned bw_mhz = 8;
	uint32_t plp = XBT_PLP_AUTO;
	enum xbt_delsys order[2];
	char *sysopt;
	DWORD werr;
	int rc, i, locked = 0;

	parse_location(access->psz_location ? access->psz_location : "", &freq_hz, &bw_mhz, &plp);
	if (freq_hz < 42000000 || freq_hz > 1002000000) {
		msg_Dbg(access, "frequenza %"PRIu64" Hz fuori gamma: lascio fare ad altri moduli", freq_hz);
		return VLC_EGENERIC;
	}
	if (bw_mhz < 5 || bw_mhz > 8)
		bw_mhz = 8;

	sys = calloc(1, sizeof(*sys));
	if (!sys)
		return VLC_ENOMEM;
	sys->tail = &sys->head;
	InitializeCriticalSection(&sys->lock);
	sys->data_ev = CreateEventA(NULL, FALSE, FALSE, NULL);
	if (!sys->data_ev) {
		DeleteCriticalSection(&sys->lock);
		free(sys);
		return VLC_ENOMEM;
	}

	rc = winusb_open(&sys->dev, 0x045E, 0x02D5, &werr);
	if (rc) {
		/* Nessuna chiavetta su WinUSB: VLC prova il modulo BDA "dtv". */
		msg_Dbg(access, "045E:02D5 %s (Win32 %lu)",
			rc == -1 ? "non presente" : "presente ma non su WinUSB o gia' in uso",
			(unsigned long)werr);
		goto error;
	}
	winusb_make_hal(&sys->dev, &sys->hal);
	sys->hal.log = hal_log_vlc;
	g_log_obj = access;

	msg_Info(access, "Xbox One Digital TV Tuner (WinUSB), plugin %s", XBT_VLC_VERSION);
	rc = device_up(access, sys);
	if (rc) {
		if (rc == -2)
			vlc_dialog_display_error(access, _("Xbox One TV Tuner"),
				_("Firmware del demodulatore mancante o non riconosciuto.\n"
				  "Copiare %s nella cartella del plugin "
				  "(o indicare la cartella nelle preferenze: xbt-fw-dir)."),
				MN88472_FW_NAME);
		goto error;
	}

	/* Ordine dei sistemi: quello scelto nella finestra, poi l'altro (salvo opzione). */
	sysopt = var_InheritString(access, "xbt-system");
	if (sysopt && !strcmp(sysopt, "dvb-t")) {
		order[0] = XBT_SYS_DVBT; order[1] = 0;
	} else if (sysopt && !strcmp(sysopt, "dvb-t2")) {
		order[0] = XBT_SYS_DVBT2; order[1] = 0;
	} else if (access->psz_name && !strcasecmp(access->psz_name, "dvb-t2")) {
		order[0] = XBT_SYS_DVBT2; order[1] = XBT_SYS_DVBT;
	} else {
		order[0] = XBT_SYS_DVBT; order[1] = XBT_SYS_DVBT2;
	}
	free(sysopt);

	for (i = 0; i < 2 && order[i] && !locked; i++) {
		msg_Dbg(access, "sintonia %"PRIu64" Hz, %u MHz, %s", freq_hz, bw_mhz,
			order[i] == XBT_SYS_DVBT ? "DVB-T" : "DVB-T2");
		rc = tune_wait(access, sys, (uint32_t)freq_hz, bw_mhz * 1000000u, order[i], plp);
		if (rc < 0) {
			msg_Err(access, "errore di comunicazione durante la sintonia");
			goto error;
		}
		if (rc > 0) {
			locked = 1;
			sys->delsys = order[i];
		}
	}
	if (!locked) {
		msg_Err(access, "nessun segnale agganciato a %"PRIu64" kHz", freq_hz / 1000);
		vlc_dialog_display_error(access, _("Xbox One TV Tuner"),
			_("Nessun segnale a %"PRIu64" kHz (%u MHz).\n"
			  "Controllare frequenza, banda e antenna."), freq_hz / 1000, bw_mhz);
		goto error;
	}

	/* Ordine verificato in Fase 1: ENABLE_VIDEO, poi le letture in coda. */
	if (dib0700_enable_video(&sys->hal, 1)) {
		msg_Err(access, "ENABLE_VIDEO fallito");
		goto error;
	}
	werr = winusb_stream_start(&sys->stream, &sys->dev, DIB0700_EP_TS_IN,
				   STREAM_BUFSIZE, STREAM_NBUFS);
	if (werr) {
		msg_Err(access, "avvio lettura TS fallito (Win32 %lu)", (unsigned long)werr);
		dib0700_enable_video(&sys->hal, 0);
		goto error;
	}
	sys->streaming = 1;
	sys->thread = CreateThread(NULL, 0, reader_thread, sys, 0, NULL);
	if (!sys->thread) {
		msg_Err(access, "creazione del thread di lettura fallita");
		goto error;
	}
	g_log_obj = NULL;
	sys->hal.log = NULL;

	access->p_sys = sys;
	/* il demultiplexer TS di VLC (riconosciuto dal contenuto) gestisce i programmi */
	access->pf_read = NULL;
	access->pf_block = Block;
	access->pf_control = Control;
	access->pf_seek = NULL;
	return VLC_SUCCESS;

error:
	shutdown_device(sys);
	g_log_obj = NULL;
	CloseHandle(sys->data_ev);
	DeleteCriticalSection(&sys->lock);
	free(sys);
	return VLC_EGENERIC;
}

static void Close(vlc_object_t *obj)
{
	stream_t *access = (stream_t *)obj;
	access_sys_t *sys = access->p_sys;

	shutdown_device(sys);
	msg_Info(access, "chiuso: ricevuti %"PRIu64" byte, scartati %"PRIu64
		 " (coda piena), coda massima %zu KB",
		 sys->bytes, sys->dropped, sys->queued_peak / 1024);
	CloseHandle(sys->data_ev);
	DeleteCriticalSection(&sys->lock);
	free(sys);
}
