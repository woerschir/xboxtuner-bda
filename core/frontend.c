// SPDX-License-Identifier: GPL-2.0-only
/*
 * Orchestrazione demod + tuner nell'ordine di dvb-core (vedi frontend.h).
 */
#include <math.h>
#include "frontend.h"
#include "mn88472.h"
#include "tda18250.h"

int xbt_fe_init(struct xbt_frontend *fe, const uint8_t *demod_fw, size_t demod_fw_len,
		int *demod_fw_loaded)
{
	int ret = mn88472_init(fe->demod, demod_fw, demod_fw_len, demod_fw_loaded);

	if (ret) {
		XBT_LOG(fe->hal, "    init demodulatore fallito: %d (%s)\n", ret, xbt_strerror(ret));
		return ret;
	}
	ret = tda18250_init(fe->tuner);
	if (ret)
		XBT_LOG(fe->hal, "    init tuner fallito: %d (%s)\n", ret, xbt_strerror(ret));
	return ret;
}

int xbt_fe_tune(struct xbt_frontend *fe, const struct xbt_tune *t)
{
	int ret;

	/* mn88472_set_frontend(): prima la validazione, poi il tuner, poi i registri. */
	ret = mn88472_check_params(t);
	if (ret)
		return ret;
	ret = tda18250_set_params(fe->tuner, t->delsys, t->freq_hz, t->bw_hz);
	if (ret) {
		XBT_LOG(fe->hal, "    sintonia tuner fallita: %d (%s)\n", ret, xbt_strerror(ret));
		return ret;
	}
	ret = mn88472_set_frontend(fe->demod, t, tda18250_get_if_hz(fe->tuner));
	if (ret)
		XBT_LOG(fe->hal, "    programmazione demodulatore fallita: %d (%s)\n",
			ret, xbt_strerror(ret));
	return ret;
}

int xbt_fe_read_status(struct xbt_frontend *fe, enum xbt_delsys delsys,
		       struct xbt_fe_status *st)
{
	return mn88472_read_status(fe->demod, delsys, st);
}

int xbt_fe_sleep(struct xbt_frontend *fe)
{
	int r1 = tda18250_sleep(fe->tuner);
	int r2 = mn88472_sleep(fe->demod);

	return r1 ? r1 : r2;
}

/*
 * mn88472_read_status():
 *   DVB-T, DVB-T2 SISO: 10*log10(65536/v) + 2 dB
 *   DVB-T2 MISO:        10*log10(16384/v) - 6 dB
 * con limite inferiore a 0 come in [THOR] (mn8847x_cnr_millidb()).
 * Usa la virgola mobile: adatto al banco di prova, non al codice kernel.
 */
int xbt_cnr_millidb(enum xbt_delsys delsys, uint32_t raw, int miso)
{
	double db;

	if (raw == 0)
		return 0;
	if (delsys == XBT_SYS_DVBT2 && miso)
		db = 10.0 * log10(16384.0 / raw) - 6.0;
	else
		db = 10.0 * log10(65536.0 / raw) + 2.0;
	return db <= 0.0 ? 0 : (int)(db * 1000.0);
}
