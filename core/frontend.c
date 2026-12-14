// SPDX-License-Identifier: GPL-2.0-only
/*
 * Orchestrazione demod + tuner nell'ordine di dvb-core (vedi frontend.h).
 */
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

/* log2(x) in virgola fissa Q16, solo aritmetica intera (x > 0). */
static int64_t ilog2_q16(uint32_t x)
{
	int n = 31;
	uint64_t y;
	int64_t res;
	int i;

	while (!(x & (1u << n)))
		n--;
	/* mantissa normalizzata in [1, 2) in Q30 */
	y = n >= 30 ? (uint64_t)x >> (n - 30) : (uint64_t)x << (30 - n);
	res = (int64_t)n << 16;
	for (i = 15; i >= 0; i--) {
		y = (y * y) >> 30;
		if (y >= (2ull << 30)) {
			y >>= 1;
			res |= (int64_t)1 << i;
		}
	}
	return res;
}

/*
 * mn88472_read_status():
 *   DVB-T, DVB-T2 SISO: 10*log10(65536/v) + 2 dB
 *   DVB-T2 MISO:        10*log10(16384/v) - 6 dB
 * con limite inferiore a 0 come in [THOR] (mn8847x_cnr_millidb()).
 * Solo aritmetica intera (usabile nel driver kernel):
 * 10*log10(a/v) [mdB] = (log2 a - log2 v) * 10000*log10(2).
 */
int xbt_cnr_millidb(enum xbt_delsys delsys, uint32_t raw, int miso)
{
	int64_t l2, mdb;
	int t2miso = delsys == XBT_SYS_DVBT2 && miso;

	if (raw == 0)
		return 0;
	l2 = ilog2_q16(t2miso ? 16384u : 65536u) - ilog2_q16(raw);
	mdb = l2 * 30103 / (10 * 65536) + (t2miso ? -6000 : 2000);
	return mdb <= 0 ? 0 : (int)mdb;
}
