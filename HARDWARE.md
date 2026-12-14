# HARDWARE.md — Componenti hardware dello Xbox One Digital TV Tuner

> Convenzione usata in tutti i documenti:
> - ✅ **VERIFICATO** — confermato leggendo il codice sorgente (riferimento file:funzione) o un file binario analizzato.
> - 🔶 **RIPORTATO** — affermato da fonti esterne (wiki, forum) ma non verificato nel codice.
> - ⚠️ **IPOTESI** — deduzione plausibile, da confermare con un esperimento.
> - ❓ **SCONOSCIUTO** — informazione mancante.
>
> Sorgenti di riferimento analizzati:
> - Linux upstream `torvalds/linux` @ `e1a93c19183` (13 dic 2026) — d'ora in poi **[UP]**
> - Fork `thor2002ro/linux-dvb-drivers-fixes` @ `f4bd80ea8b8` (20 nov 2026) — d'ora in poi **[THOR]**

## 1. Identità USB

| Proprietà | Valore | Stato | Fonte |
|---|---|---|---|
| Vendor ID | `0x045E` (Microsoft) | ✅ | [UP] `include/media/dvb-usb-ids.h`: `USB_VID_MICROSOFT 0x045e` |
| Product ID | `0x02D5` | ✅ | [UP] `include/media/dvb-usb-ids.h`: `USB_PID_MICROSOFT_XBOX_ONE_TUNER 0x02d5` |
| Nome nel driver | "Microsoft Xbox One Digital TV Tuner" | ✅ | [UP] `dib0700_devices.c` (tabella `dib0700_devices[]`, ultima voce) |
| Stringa iProduct | "Xbox USB Tuner" | ✅ | misura Fase 0 (Windows `BusReportedDeviceDesc`, 13 dic 2026) |
| bcdDevice / bcdUSB | `0x0110` / `0x0200` | ✅ | misura Fase 0 (descrittore del dispositivo) |
| Hardware ID Windows | `USB\VID_045E&PID_02D5&REV_0110`, `USB\VID_045E&PID_02D5` | ✅ | misura Fase 0 |
| Compatible ID Windows | `USB\COMPAT_VID_045E&Class_FF&SubClass_00&Prot_00`, …, `USB\Class_FF` | ✅ | misura Fase 0 |
| Driver Windows senza intervento | nessuno (Problem Code 28 = driver non installato) | ✅ | misura Fase 0 su Windows build 26H2 |
| PID dopo il caricamento firmware | invariato (nessuna ri-enumerazione) | ✅ | [UP] `DIB0700_DEFAULT_DEVICE_PROPERTIES`: `.no_reconnect = 1` |
| Velocità USB richiesta | High-Speed (USB 2.0) obbligatoria | ✅ | [UP] `dvb-usb-init.c:dvb_usb_adapter_init()` rifiuta FULL speed se l'adattatore non ha PID filter; la voce Xbox non dichiara `DVB_USB_ADAP_HAS_PID_FILTER` |

## 2. Componenti confermati

### 2.1 Bridge USB — DiBcom DiB0700 (famiglia DiB07x0)

- ✅ Il dispositivo è gestito dal driver `dvb-usb-dib0700` ([UP] `drivers/media/usb/dvb-usb/dib0700_core.c`, `dib0700_devices.c`).
- 🔶 Il wiki LinuxTV indica la variante **DiBcom 0700C**. Il codice non distingue le varianti.
- ✅ Richiede firmware RAM: `dvb-usb-dib0700-1.20.fw` ([UP] `DIB0700_DEFAULT_DEVICE_PROPERTIES.firmware`).
- ✅ Funzioni esposte dal firmware e usate per questo dispositivo: GPIO, master I²C (API "nuova" della 1.20), streaming TS su bulk IN, lettura versione.
- ⚠️ Osservazione sul firmware: il primo record dati inizia con `9d e3 bf 98`, che corrisponde all'istruzione SPARC `save %sp, -104, %sp`. Questo suggerisce (non dimostra) un core CPU SPARC/LEON nel bridge. È irrilevante per il port, perché il firmware è opaco.
- ❓ Datasheet DiB0700: **non pubblico**. Tutto ciò che si sa del protocollo proviene dal driver Linux (scritto originariamente da DiBcom, © 2005-6 DiBcom SA).

GPIO usati dal dispositivo Xbox ([UP] `dib0700_devices.c:xbox_one_attach()`, valori da `dib07x0.h`):

| Nome Linux | Valore inviato nel comando | Funzione (dal commento nel codice) |
|---|---|---|
| `GPIO6` | `8` | "fe power enable" (alimentazione front-end) |
| `GPIO10` | `15` | "demod reset" (reset del demodulatore, attivo basso secondo la sequenza 1→0→1) |

### 2.2 Demodulatore — Panasonic MN88472

- ✅ Istanziato in `xbox_one_attach()` come client I²C `"mn88472"` all'indirizzo **0x18** (7 bit).
- ✅ Il chip risponde su **tre indirizzi I²C**, uno per banco di registri: `0x18` (banco 0, DVB-T), `0x1A` (banco 1, DVB-C), `0x1C` (banco 2, DVB-T2/comune). Fonte: [UP] `mn88472.c:mn88472_probe()`, commento: *"Used addresses are 0x18, 0x1a and 0x1c"*. I nomi dei banchi seguono [THOR] `mn88472_priv.h`.
- ✅ Vincolo: il banco 2 (0x1C) **non supporta I/O sequenziale**, solo letture/scritture di un registro alla volta ([UP] commento in `mn88472_probe()`).
- ✅ Chip ID: registro `0xFF` del banco 2 deve valere `0x02` ([UP] `mn88472_probe()`). **Misurato: `0x02`** (Fase 1). Dopo il reset, il registro di stato firmware `0x18:0xF5` vale `0x21` (bit0 = 1: firmware da caricare).
- ✅ Standard dichiarati dal driver: `SYS_DVBT`, `SYS_DVBT2`, `SYS_DVBC_ANNEX_A` ([UP] `mn88472_ops.delsys`). **Nessun supporto ATSC.**
- ✅ Configurazione specifica Xbox ([UP] `xbox_one_attach()`):
  - `xtal = 20500000` (cristallo/clock 20,5 MHz)
  - `ts_mode = PARALLEL_TS_MODE` (uscita TS parallela verso il bridge)
  - `ts_clock = FIXED_TS_CLOCK`
  - `i2c_wr_max = 22` (massimo 22 byte per scrittura I²C, quindi 21 byte di payload firmware per transazione)
- ✅ Richiede firmware: `dvb-demod-mn88472-02.fw` (2005 byte, SHA-256 `7c5f7cd2…c8cb94e`, verificato in [THOR] `firmware/`).
- ❓ Datasheet MN88472: **non pubblico**. [THOR] dichiara di aver allineato i nomi dei registri a un header Panasonic `MN88472.h` presente in un mirror dell'SDK HiSilicon. Questo documento non lo ha verificato e la sua licenza non è chiara (vedi RISKS.md).

### 2.3 Tuner RF — NXP TDA18250

- ✅ Istanziato in `xbox_one_attach()` come client I²C `"tda18250"` all'indirizzo **0x60**, sullo **stesso bus I²C del bridge** (nessun I²C gate: `mn88472_ops` non definisce `i2c_gate_ctrl`).
- ✅ Identificazione ([UP] `tda18250.c:tda18250_probe()`): registri 0x00..0x02. ID1 = `0xC7` (master) o `0x47` (slave), ID2 = `0x4A`, ID3 = `0x20` (TDA18250**A**HN) o `0x21` (TDA18250**B**HN).
- ✅ **Misurato (Fase 1, 14 dic 2026)**: ID `C7 4A 21` = **TDA18250BHN, master**, coerente con il wiki LinuxTV.
- ✅ Configurazione Xbox ([UP] `xbox_one_attach()`):
  - cristallo **27 MHz** (`TDA18250_XTAL_FREQ_27MHZ`)
  - `loopthrough = true`
  - IF (kHz): DVB-T 6 MHz → 3950, 7 MHz → 4450, 8 MHz → 4950; DVB-C 6/8 MHz → 4950; ATSC → 4079 (inutilizzato, perché il demodulatore non supporta ATSC)
- ✅ Range di frequenza dichiarato: 42–870 MHz ([UP] `tda18250_ops.info`).
- ✅ Nessun firmware.
- ❓ Datasheet TDA18250: nessuna copia pubblica è stata verificata in questa indagine.

## 3. Schema a blocchi (verificato dal codice)

```
 Antenna ──► [TDA18250 @0x60] ──IF (3,95–4,95 MHz)──► [MN88472 @0x18/0x1A/0x1C]
                 ▲  xtal 27 MHz                            │ xtal 20,5 MHz
                 │                                         │ TS parallelo, clock fisso
                 │ I²C (bus "frontend" del bridge)         ▼
                 └──────────────────────────────── [DiB0700 USB bridge] ──USB 2.0 HS──► Host
                                                    GPIO6 = alimentazione FE
                                                    GPIO10 = reset demod
```

## 4. Standard televisivi

| Standard | Supportato dal codice Linux? | Note |
|---|---|---|
| DVB-T | ✅ sì | Banda 5/6/7/8 MHz nel demod; il tuner ha tabelle per 6/7/8 MHz (5 MHz finisce nella tabella "≤6 MHz") |
| DVB-T2 | ✅ sì nel codice (`SYS_DVBT2`, PLP ID al registro 0x32 del banco 2) | 🔶 Wiki LinuxTV: *"several reports that the driver in kernel 4.16 does not work very well for DVB-T2 reception in Germany"*; funziona in UK e Finlandia. [THOR] corregge la selezione PLP e i falsi lock. **Da validare sul campo.** |
| DVB-C (Annex A) | ✅ sì nel codice | Il prodotto è commercializzato per DVB-T/T2/C (🔶) |
| ATSC | ❌ no | Il MN88472 non lo supporta. |

### 4.1 Distinzione importante: questo NON è il prodotto Hauppauge

Questo progetto riguarda **solo** il dispositivo a marchio **Microsoft** "Xbox One Digital TV Tuner", USB **`045E:02D5`** (DiB0700 + MN88472 + TDA18250, DVB-T/T2/C). È l'unico dispositivo supportato dalla voce `xbox_one_attach()` del driver Linux.

Il **"Digital TV Tuner for Xbox One" venduto da Hauppauge** (es. il modello ATSC per gli USA) è un **prodotto diverso**:
- non va confuso con 045E:02D5 né trattato come lo stesso hardware rimarchiato;
- i driver e il software Hauppauge (WinTV) **non sono un riferimento** per questo progetto e non vanno usati come fonte;
- ❓ i suoi ID USB e il suo chipset non sono stati analizzati qui e non vanno dati per scontati.

## 5. Firmware

| File | Dimensione | SHA-256 | Destinazione | Licenza |
|---|---|---|---|---|
| `dvb-usb-dib0700-1.20.fw` | 33768 B | `74f5ffeb43767e1af6d379d6cc2e0efeaa54455d030bcd71d95f0f2a908c672a` | RAM del DiB0700 (via bulk EP 0x01) | ✅ Permissiva (stile ISC, © 2009 DiBcom), testo in [THOR] `firmware/LICENSE.dib0700` |
| `dvb-demod-mn88472-02.fw` | 2005 B | `7c5f7cd2675d0c69cae61bc4f0a442d9a0f7907fdc16fbd4c2ca34ab6c8cb94e` | MN88472 (via I²C, registro 0xF6 del banco 0) | ❓ **Nessuna licenza esplicita** di ridistribuzione (estratto da un pacchetto driver Windows di terze parti, secondo [THOR] `firmware/README.md`) |

Analisi strutturale del firmware DiB0700 (eseguita in questa indagine, script Python su file [THOR]):
- 1610 record in formato binario "hexline" (non Intel HEX testuale): `len, addr_lo, addr_hi, type, data[len], chk`.
- 1 record di tipo `0x04` (indirizzo esteso) = `0x7000_0000`, 1608 record dati (`0x00`), 1 record di fine (`0x01`).
- Tutti i checksum sono validi (somma dei byte del record ≡ 0 mod 256).
- L'indirizzo di avvio usato dal driver (`JUMPRAM`) è `0x70000000`, coerente con il record esteso.

## 6. Informazioni mancanti

1. ✅ **Risolto (Fase 0)**: descrittore USB completo, vedi USB_PROTOCOL.md §1.1.
2. ✅ Risolto (Fase 1): dopo il caricamento di `dvb-usb-dib0700-1.20.fw`, `GET_VERSION` restituisce hw=`0x66`, rom=`0x11`, ram=`0x00010200`, tipo=`0`.
3. ✅ Risolto (Fase 1): TDA18250**B**HN/**M**.
4. ❓ Presenza di altri componenti sulla PCB (EEPROM, LNA, alimentazione) e loro ruolo. Il driver usa `bus_mode=1` ("frontend bus"), il che implica l'esistenza di un bus "eeprom" (`bus_mode=0`) mai usato per questo dispositivo.
5. ❓ Datasheet di tutti e tre i chip.
