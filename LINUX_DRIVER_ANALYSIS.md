# LINUX_DRIVER_ANALYSIS.md — Analisi del driver Linux

Legenda: ✅ verificato nel codice · 🔶 riportato · ⚠️ ipotesi · ❓ sconosciuto.
**[UP]** = `torvalds/linux` @ `e1a93c19183` (13 dic 2026). **[THOR]** = `thor2002ro/linux-dvb-drivers-fixes` @ `f4bd80ea8b8` (20 nov 2026), che contiene copie modificate dei file upstream sotto `upstream/linux/`.
🔶 Il supporto è stato introdotto in mainline con Linux **4.16** (serie di patch di Olli Salonen, 2017; commit `c4d84547d5ae` "dib0700: add support for Xbox One Digital TV Tuner" secondo indici esterni, non verificato tramite `git log` in questo ambiente).

## 1. Mappa dei file

| Ruolo | File [UP] | Funzioni chiave |
|---|---|---|
| Probe USB, bridge, I²C, GPIO, firmware, streaming | `drivers/media/usb/dvb-usb/dib0700_core.c` | `dib0700_probe` (876), `dib0700_disconnect` (911), `dib0700_identify_state` (375), `dib0700_download_firmware` (507), `dib0700_jumpram` (476), `dib0700_get_version` (21), `dib0700_set_gpio` (108), `dib0700_i2c_xfer_new` (158), `dib0700_set_usb_xfer_len` (128), `dib0700_streaming_ctrl` (583), `dib0700_rc_setup` (807) |
| Definizione comandi e stato | `drivers/media/usb/dvb-usb/dib0700.h`, `dib07x0.h` | `REQUEST_*`, `struct dib0700_state`, `enum dib07x0_gpios` |
| Tabella dispositivi + attach Xbox | `drivers/media/usb/dvb-usb/dib0700_devices.c` | `xbox_one_attach` (3738), `DIB0700_DEFAULT_DEVICE_PROPERTIES` (4007), `DIB0700_DEFAULT_STREAMING_CONFIG`, voce `MICROSOFT_XBOX_ONE_TUNER` (3911, 4001, 5241) |
| Framework dvb-usb (v1) | `dvb-usb-init.c` | `dvb_usb_device_init` (267), `dvb_usb_find_device` (210), `dvb_usb_adapter_init` |
| | `dvb-usb-firmware.c` | `dvb_usb_download_firmware` (87), `dvb_usb_get_hexline` (124) |
| | `dvb-usb-dvb.c` | `dvb_usb_ctrl_feed` (14), `dvb_usb_adapter_frontend_init` (276), `dvb_usb_fe_wakeup`, `dvb_usb_fe_sleep` |
| | `dvb-usb-urb.c`, `usb-urb.c` | `dvb_usb_data_complete`, `usb_urb_init/submit/kill`, `usb_urb_complete` |
| | `dvb-usb-i2c.c` | `dvb_usb_i2c_init` (registra l'adattatore I²C con `dib0700_i2c_algo`) |
| Demodulatore | `drivers/media/dvb-frontends/mn88472.c`, `mn88472.h`, `mn88472_priv.h` | `mn88472_probe` (575), `mn88472_init` (394), `mn88472_set_frontend` (199), `mn88472_read_status` (17), `mn88472_sleep` (504), `mn88472_get_tune_settings` (10) |
| Tuner | `drivers/media/tuners/tda18250.c`, `tda18250.h`, `tda18250_priv.h` | `tda18250_probe` (744), `tda18250_init` (120), `tda18250_set_params` (493), `tda18250_set_agc` (249), `tda18250_pll_calc` (428), `tda18250_wait_for_irq` (83), `tda18250_power_control` (13), `tda18250_sleep` (711), `tda18250_get_if_frequency` (702) |
| Core DVB (demux, frontend thread) | `drivers/media/dvb-core/*` | non portabili: su Windows sono sostituiti da BDA/DirectShow |
| Kconfig | `drivers/media/usb/dvb-usb/Kconfig` | `DVB_USB_DIB0700` seleziona `DVB_MN88472` e `MEDIA_TUNER_TDA18250` |

## 2. Sequenza di inizializzazione completa (dalla connessione USB alla ricezione)

### Fase A — Probe USB
1. Il core USB trova la corrispondenza `045e:02d5` in `dib0700_usb_id_table` e chiama `dib0700_probe()`.
2. `dib0700_probe()` scorre `dib0700_devices[]` chiamando `dvb_usb_device_init()` per ciascuna voce, finché una non accetta il dispositivo.
3. `dvb_usb_find_device()`: l'ID Xbox è nell'array **cold_ids** della sua voce, quindi `cold = 1`. Poi `identify_state = dib0700_identify_state()` **sovrascrive** `cold` in base all'esito di `GET_VERSION` (≤0 byte → freddo).

### Fase B — Firmware del bridge (solo se freddo)
4. `dvb_usb_download_firmware()`: `request_firmware("dvb-usb-dib0700-1.20.fw")`, poi `dib0700_download_firmware()`:
   - record per record su bulk EP 0x01 (formato in USB_PROTOCOL.md §4.2)
   - `JUMPRAM 0x70000000`, attesa di 500 ms
   - `GET_VERSION` e regolazione della dimensione buffer TS (3948 B se ramversion ≥ 0x10201)
5. `no_reconnect = 1`: l'inizializzazione prosegue sullo stesso dispositivo USB, senza ri-enumerazione.

### Fase C — Inizializzazione dvb-usb
6. `dvb_usb_init()` → `dvb_usb_i2c_init()` (registra l'adattatore I²C) → `dvb_usb_adapter_init()`:
   - controllo velocità: FULL speed ⇒ `-ENODEV` (nessun PID filter hardware)
   - `max_feed_count = 255`, filtraggio PID **software**
   - `dvb_usb_adapter_stream_init()` (alloca 4 URB bulk su EP 0x82)
   - `dvb_usb_adapter_dvb_init()` (crea demux/dvr)
   - `dvb_usb_adapter_frontend_init()` chiama `frontend_attach = xbox_one_attach()`. `tuner_attach` non è definito: il tuner viene collegato dentro `xbox_one_attach`.
7. Tornando in `dib0700_probe()`: `dib0700_get_version()` memorizza `st->fw_version`; `nb_packet_buffer_size = 21`; `dib0700_rc_setup()` (inutile per Xbox).

### Fase D — `xbox_one_attach()` (dib0700_devices.c:3738)
```c
st->fw_use_new_i2c_api = 1;            // I²C tramite comandi 0x12/0x13
st->disable_streaming_master_mode = 1; // ENABLE_VIDEO byte2 = 0x00
GPIO6  out 0; sleep 30ms; GPIO6 out 1; sleep 30ms;                 // alimentazione FE
GPIO10 out 1; 30ms; GPIO10 out 0; 30ms; GPIO10 out 1; 30ms;        // reset demod
mn88472 @0x18 { fe, i2c_wr_max=22, xtal=20500000, PARALLEL, FIXED_CLOCK }
tda18250 @0x60 { IF T6=3950 T7=4450 T8=4950 C6=4950 C8=4950 ATSC=4079 kHz,
                 loopthrough=true, xtal=27MHz, fe }
```
8. `mn88472_probe()`:
   - crea client fittizi su 0x1A e 0x1C
   - legge l'ID chip (banco2 reg 0xFF == 0x02)
   - `banco2 reg 0x05 = 0x3E` (sleep: il chip parte attivo)
   - espone `dvb_frontend` con `delsys = {DVBT, DVBT2, DVBC_ANNEX_A}`
9. `tda18250_probe()`:
   - legge l'ID (0x00..0x02)
   - copia `tda18250_ops` in `fe->ops.tuner_ops`
   - mette il tuner in **standby** (con loopthrough: `R25 bits[7:6]=10`, `R06 bits[2:0]=010`, `R10 bit7=0`)
10. `dvb_register_frontend()`. Il core avvolge `fe->ops.init/sleep` con `dvb_usb_fe_wakeup/sleep` (che per dib0700 non fanno nulla di specifico: nessun `power_ctrl`).

### Fase E — Apertura del frontend (applicazione apre `/dev/dvb/adapterN/frontend0`)
Il thread `dvb_frontend` chiama `fe->ops.init` (demod) e poi `tuner_ops.init`.

**`mn88472_init()`** (riga 394):
1. Power-up: `b2[0x05]=0x00`, `b2[0x0B]=0x00`, `b2[0x0C]=0x00`
2. Se `b0[0xF5] & 0x01` = 0, il firmware è già in esecuzione: salta al punto 6
3. `b0[0xF5]=0x03` (modalità download)
4. Firmware a blocchi di `i2c_wr_max-1 = 21` byte, scritti sul registro **fisso** `b0[0xF6]` (porta dati programma; [THOR] usa `regmap_noinc_write` per renderlo esplicito. ⚠️ Sul bus il pacchetto è identico: `[0xF6, 21 byte]`)
5. Controllo di parità: `b0[0xF8] & 0x10` ≠ 0 ⇒ errore; poi `b0[0xF5]=0x00` (esecuzione)
6. TS: `b2[0x08] = 0x00` (parallelo); `b0[0xD9] = 0xE1` (clock fisso)
7. `active = true`

**`tda18250_init()`** (riga 120):
1. Power normal: `R06 bits[2:0]=0`, `R25 bits[7:6]=11`; attesa di 20 ms
2. Solo la prima volta (`!warm`):
   - 34 registri di default (tabella `init_regs`)
   - 5 registri XTAL per 27 MHz `{0x69,0x78,0x8D,0x80,0x1B}` su 0x4D..0x51
   - `R10 bit7 = 0` (loopthrough on)
   - pulizia IRQ `R0A=0x82`; avvio HW init `R2A=0x70`, `R2B=0x01`; attesa IRQ `R08 & 0x82` (max 500 ms, poll ogni 10 ms)
   - calibrazione `R2A=0x02`, `R2B=0x01`; attesa IRQ `0x81`
   - `warm = true`
3. Accensione LNA: `R0C bit7 = 0`

### Fase F — Sintonizzazione (`FE_SET_FRONTEND`)
`mn88472_set_frontend()` (riga 199), nell'ordine:
1. Selezione dei valori per lo standard:

   | | delivery `b2[0x03]` | `b0[0xB4]` | `b0[0xCD]` | `b0[0xD4]` | `b0[0xD6]` |
   |---|---|---|---|---|---|
   | DVB-T | 0x02 | 0x00 | 0x1F | 0x0A | 0x48 |
   | DVB-T2 | 0x03 | 0xF6 | 0x01 | 0x09 | 0x46 |
   | DVB-C | 0x04 | 0x00 | 0x17 | 0x09 | 0x48 |

2. Banda (T/T2): 5/6/7/8 MHz → `b2[0x04]` = 3/2/1/0, più 7 coefficienti su `b2[0x13..0x19]` (tabelle nel codice)
3. **Programmazione del tuner**: `tuner_ops.set_params()` = `tda18250_set_params()`, poi `get_if_frequency()`
4. `b2[0x00]=0x66`, `b2[0x01]=0x00`, `b2[0x02]=0x01` ([THOR] le chiama `PLL_SETTING_1/2`, `PLL_CONTROL` e le marca "20,5 MHz", coerente con lo xtal Xbox)
5. IF NCO: `round(IF_Hz × 2^24 / 20500000)` in 3 byte su `b2[0x10..0x12]`
6. Registri dello standard (tabella sopra); DVB-T: `b0[0x07]=0x26`, `b0[0x00]=0xBA`, `b0[0x01]=0x13`; DVB-T2: `b2[0x2B]=0x13`, `b2[0x4F]=0x05`, `b1[0xF6]=0x05`, **PLP ID** in `b2[0x32]` (0 se `NO_STREAM_ID_FILTER`)
7. Reset FSM: `b2[0xF8]=0x9F`
8. `get_tune_settings`: `min_delay_ms = 1000`

`tda18250_set_params()` (riga 493):
1. Scelta della tabella (DVBT_6/7/8, DVBC_6/8) e scrittura **read-modify-write** di 16 registri (`delsys_params`)
2. Se l'IF è cambiata: `R26 = IF_kHz/50`
3. `tda18250_set_agc()` (riga 249): RF_BPF, H3H5, AGC1 = 4 per T/T2, AGC2/AGC3 dipendenti dalla frequenza (soglia 320 MHz), ecc.
4. `R1A bits[1:0]=01`, `R14 bit6=0`
5. Frequenza RF in kHz, big-endian 24 bit, su `R27..R29`
6. Pulizia IRQ `R0A=0x88`; tune `R2A=0x01`, `R2B=0x01`; attesa IRQ `0x88`
7. `tda18250_pll_calc()`: legge `R34`, calcola `fvco = lopd·scale·(f_kHz + IF_kHz)`, sceglie rdiv/ndiv/icp (per 27 MHz: soglie 6643000 e 6811000)
8. `R4F bits[7:5]`, pulizia IRQ, `R46 bits[2:0]=0`, `R39 bits[1:0]=0`, secondo tune con attesa IRQ
9. 20 ms, `R2B bit2=1`, 20 ms, ripristino `R1A=11`, `R14 bit6=1`, charge pump `R46 = icp`
   - ⚠️ Bug upstream: l'errore dell'ultima scrittura viene ignorato (`return 0`); corretto in [THOR].

### Fase G — Stato e statistiche (`mn88472_read_status`, riga 17)
| Standard | Registro di lock | Soglie |
|---|---|---|
| DVB-T | `b0[0x7F] & 0x0F` | ≥ 0x09 ⇒ LOCK completo |
| DVB-T2 | `b2[0x92] & 0x0F` | ≥0x0D LOCK; ≥0x0A VITERBI; ≥0x07 CARRIER |
| DVB-C | `b1[0x84]` | (vedi codice) |

- **Forza del segnale**: `b2[0x8E]`, `b2[0x8F]` (letti singolarmente), `u = b0<<8 | b1 | b0>>2`, scala **relativa** (non dBm)
- **CNR**: DVB-T `b0[0x9C..0x9D]` → `10·log10(65536/v)+2` dB; DVB-T2 `b2[0xBC..0xBE]` (formule diverse SISO/MISO); DVB-C `b1[0xA1..0xA4]`
- **Errori di blocco**: `b0[0xE1..0xE4]` (contatori accumulati)
- [THOR] aggiunge: rifiuto dei falsi lock tramite flag di errore, `stats_mask`, lettura dei parametri rilevati (TPS/L1).

### Fase H — Streaming
`dvb_usb_ctrl_feed()`, al primo PID richiesto: `dib0700_streaming_ctrl(1)`, cioè `SET_USB_XFER_LEN(21)` + `ENABLE_VIDEO 0F 10 01 00`, poi sottomissione delle URB. Ogni URB completata passa a `dvb_dmx_swfilter()`. All'ultimo PID rimosso: kill delle URB, poi `ENABLE_VIDEO` OFF.

### Fase I — Sleep / chiusura
- `mn88472_sleep()`: `b2[0x0C]=0x30`, `b2[0x0B]=0x30`, `b2[0x05]=0x3E`
- `tda18250_sleep()`: LNA (`R0C bit7`), `if_frequency=0`, standby
- Disconnessione: `dib0700_disconnect()` rimuove i client I²C. [THOR] corregge l'ordine (detach del frontend prima dell'unregister) per evitare use-after-free.

## 3. Correzioni significative nel fork thor2002ro (rilevanti per il porting)

| Area | Problema upstream | Correzione [THOR] | Lezione per Windows |
|---|---|---|---|
| `dib0700_ctrl_wr` | trasferimenti corti considerati successo | `-EIO` se `status != txlen` | verificare sempre `TransferBufferLength` restituito |
| I²C read/write | lunghezze non verificate | errore se la lunghezza non coincide | idem |
| `dib0700_get_version` | shift con segno su `u8 << 24` | cast `(u32)` | usare tipi senza segno |
| Buffer bulk | 3948 B non multiplo di 512 | `roundup(…, 512)` | buffer multipli di `wMaxPacketSize` |
| Disconnect | ordine detach/unregister | detach prima | rispettare l'ordine di teardown |
| `usb-urb.c` | nessun recupero da errori bulk | recupero: clear halt / reset porta | gestire STALL/errori sulla pipe TS |
| `tda18250` | errori ignorati, standby non verificato | propagazione degli errori | |
| `mn88472` | PLP / falsi lock / stato residuo tra sintonizzazioni | numerose correzioni (vedi README [THOR]) | **usare [THOR] come riferimento comportamentale per DVB-T2** |

## 4. Cosa NON fa il driver Linux (e quindi non sappiamo)
- Non imposta la velocità I²C (`SET_I2C_PARAM`) né il clock (`SET_CLOCK`) per Xbox.
- Non usa un filtro PID hardware: tutto il TS passa sull'USB.
- Non gestisce il telecomando.
- Non legge EEPROM (MAC/seriale/calibrazione).
- Nessuna gestione esplicita di suspend/resume per Xbox.
