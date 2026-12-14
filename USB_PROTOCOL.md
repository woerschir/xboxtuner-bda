# USB_PROTOCOL.md — Protocollo USB del bridge DiB0700 (variante Xbox One)

Legenda stati: ✅ verificato nel codice · 🔶 riportato da terzi · ⚠️ ipotesi · ❓ sconosciuto.
Riferimenti: **[UP]** = Linux upstream `drivers/media/usb/dvb-usb/` @ `e1a93c19183`. I numeri di riga si riferiscono a quel commit.

Tutti i comandi descritti qui sono **ricavati dal driver Linux**. Non sono stati inventati comandi aggiuntivi.

## 1. Endpoint

| Endpoint | Tipo | Direzione | Uso | Stato |
|---|---|---|---|---|
| EP0 | Control | IN/OUT | Tutti i comandi vendor (GPIO, I²C, versione, streaming) | ✅ `dib0700_core.c` |
| `0x01` | Bulk | OUT | Download firmware e `JUMPRAM` (solo a dispositivo "freddo") | ✅ `dib0700_download_firmware()` / `dib0700_jumpram()` usano `usb_sndbulkpipe(udev, 0x01)` |
| `0x82` | Bulk | IN | Transport Stream MPEG-2 | ✅ `DIB0700_DEFAULT_STREAMING_CONFIG(0x82)` nella voce Xbox |
| `0x81` | Bulk (✅ misurato) | IN | Telecomando (non usato su Xbox) | ✅ `dib0700_rc_setup()` (riga 807) lo apre se `fw_version >= 0x10200` e l'interfaccia ha ≥2 endpoint. Per Xbox non c'è `rc_dev`, quindi i dati vengono scartati. 🔶 Wiki LinuxTV: "no remote controller support" |

### 1.1 Descrittori misurati sul dispositivo reale (Fase 0, 13 dic 2026)

Fonte: `tools/xboxtuner-probe.ps1` su Windows build 26H2, dispositivo **senza driver** (stato "freddo", firmware ROM). Descrittori letti dall'hub, come fa USBView.

**Device descriptor** (raw `12 01 00 02 00 00 00 40 5E 04 D5 02 10 01 01 02 03 01`):

| Campo | Valore |
|---|---|
| bcdUSB | 2.00 |
| bDeviceClass / SubClass / Protocol | 00 / 00 / 00 (classe definita a livello di interfaccia) |
| bMaxPacketSize0 | 64 |
| idVendor / idProduct / bcdDevice | 045E / 02D5 / 0110 |
| iManufacturer / iProduct / iSerial | 1 / 2 / 3 (prodotto: "Xbox USB Tuner"; seriale presente, non riportato qui) |
| bNumConfigurations | 1 |
| Velocità di connessione | **High-Speed (480 Mb/s)** |

**Configuration descriptor** (wTotalLength = 46, raw `09 02 2E 00 01 01 00 A0 FA` + interfaccia + 4 endpoint):

| Elemento | Valore |
|---|---|
| bNumInterfaces | **1** (dispositivo non composito: non c'è `usbccgp`, il driver si associa al dispositivo intero) |
| bConfigurationValue | 1 |
| bmAttributes | 0xA0 (alimentato dal bus, remote wakeup supportato) |
| MaxPower | 500 mA |
| Interfaccia 0, alt 0 | Classe **FF** (vendor-specific), SubClass 00, Protocol 00, 4 endpoint, nessuna altra alternate setting |

| Endpoint | Tipo | wMaxPacketSize | Uso secondo il driver Linux | Stato |
|---|---|---|---|---|
| `0x01` OUT | Bulk | 512 | download firmware + `JUMPRAM` | ✅ coerente con `dib0700_download_firmware()` |
| `0x81` IN | Bulk | 512 | telecomando: `dib0700_rc_setup()` usa `endpoint[1]` (indice 1 dell'array = `0x81`) e una pipe bulk sul numero 1 | ✅ coerente; non usato per Xbox |
| `0x82` IN | Bulk | 512 | **Transport Stream** | ✅ coerente con `DIB0700_DEFAULT_STREAMING_CONFIG(0x82)` |
| `0x83` IN | Bulk | 512 | non usato per Xbox | ⚠️ ipotesi: secondo canale TS del DiB0700 (`dib0700_streaming_ctrl()` associa gli endpoint 2 e 3 ai canali 0 e 1 sui dispositivi a doppio adattatore) |

Altre osservazioni:
- ⚠️ La richiesta della lista delle lingue (stringa 0), delle stringhe 1 e 2 e del *device qualifier* ha restituito errore (`ERROR_GEN_FAILURE`, Win32 31); la stringa 3 (seriale) invece è stata letta. Windows legge comunque "Xbox USB Tuner" durante l'enumerazione. Ipotesi: il ROM del bridge gestisce in modo limitato alcune richieste di descrittore. È irrilevante per il driver, ma conviene non dipendere da queste letture.
- ⚠️ Questi descrittori sono quelli del firmware **ROM**. Dato che dopo il caricamento del firmware RAM il dispositivo non si ri-enumera (`no_reconnect`), Windows continuerà a usare questi descrittori. Da confermare nella Fase 1.
- Nella misura il tuner era collegato tramite un **hub Genesys Logic `05E3:0610`** e non direttamente alla porta del controller xHCI. Dato l'assorbimento dichiarato di 500 mA, nei test di streaming conviene provare anche il collegamento diretto o un hub alimentato.

## 2. Formato generale dei comandi vendor su EP0

Tutti usano `bmRequestType = USB_TYPE_VENDOR` (0x40 OUT / 0xC0 IN), recipient = device, timeout `USB_CTRL_GET_TIMEOUT` (5000 ms in Linux).

### 2.1 Scrittura generica — `dib0700_ctrl_wr()` (riga 53)
```
bmRequestType = 0x40 (vendor, host→device)
bRequest      = tx[0]          (il codice comando è anche il primo byte del payload)
wValue        = 0
wIndex        = 0
data          = tx[0..txlen-1] (il buffer COMPLETO, comando incluso)
```
✅ Nota importante: il byte di comando è **ripetuto** sia in `bRequest` sia in `data[0]`.

### 2.2 Lettura generica — `dib0700_ctrl_rd()` (riga 71)
Usata solo dal percorso I²C legacy (non dal dispositivo Xbox). È documentata solo per completezza.

## 3. Tabella dei comandi (da `dib0700.h`)

| Codice | Nome | Usato per Xbox? | Note |
|---|---|---|---|
| `0x00` | `REQUEST_SET_USB_XFER_LEN` | ✅ sì, se fw ≥ 0x10201 | |
| `0x02` | `REQUEST_I2C_READ` | ❌ (legacy) | |
| `0x03` | `REQUEST_I2C_WRITE` | ❌ (legacy) | |
| `0x04` | `REQUEST_POLL_RC` | ❌ | deprecato dalla fw 1.20 |
| `0x08` | `REQUEST_JUMPRAM` | ✅ (via bulk EP 0x01, non EP0) | |
| `0x0B` | `REQUEST_SET_CLOCK` | ❌ non chiamato da `xbox_one_attach()` | |
| `0x0C` | `REQUEST_SET_GPIO` | ✅ | |
| `0x0F` | `REQUEST_ENABLE_VIDEO` | ✅ | avvio/arresto streaming |
| `0x10` | `REQUEST_SET_I2C_PARAM` | ❌ non chiamato per Xbox | ⚠️ si usa quindi la velocità I²C di default del firmware (❓ valore sconosciuto) |
| `0x11` | `REQUEST_SET_RC` | ❌ | |
| `0x12` | `REQUEST_NEW_I2C_READ` | ✅ | `fw_use_new_i2c_api = 1` |
| `0x13` | `REQUEST_NEW_I2C_WRITE` | ✅ | |
| `0x15` | `REQUEST_GET_VERSION` | ✅ | |

## 4. Dettaglio dei comandi usati

### 4.1 `GET_VERSION` (0x15) — `dib0700_get_version()` (riga 21), `dib0700_identify_state()` (riga 375)
```
IN  bmRequestType=0xC0 bRequest=0x15 wValue=0 wIndex=0 wLength=16
risposta (big-endian, 4×u32):
  [0..3]   hwversion
  [4..7]   romversion
  [8..11]  ramversion   ← usata come st->fw_version
  [12..15] fwtype
```
✅ **Rilevamento stato freddo/caldo**: `dib0700_identify_state()` considera il dispositivo "freddo" (firmware da caricare) se il trasferimento restituisce `≤ 0` byte, cioè errore o stall.
✅ **Misurato su Windows (Fase 1)**: a freddo la richiesta fallisce **subito** con `ERROR_GEN_FAILURE` (Win32 31, tipico di uno STALL), senza attendere il timeout. Dopo il firmware la risposta è `hw=0x00000066 rom=0x00000011 ram=0x00010200 tipo=0x00000000`.

### 4.2 Download firmware — `dib0700_download_firmware()` (riga 507)
Per ogni record del file `.fw` (parser `dvb_usb_get_hexline()`, `dvb-usb-firmware.c:124`):
```
Bulk OUT EP 0x01, lunghezza = len+5, timeout 1000 ms:
  buf[0] = len
  buf[1] = (addr >> 8) & 0xFF      ← NB: big-endian sui 16 bit bassi
  buf[2] = addr & 0xFF
  buf[3] = type
  buf[4..4+len-1] = data
  buf[4+len] = chk
```
Formato del file su disco: `b[0]=len, b[1]=addr_lo, b[2]=addr_hi, b[3]=type, data, chk`. Il driver **riordina** i byte dell'indirizzo prima dell'invio.
✅ Per i record di tipo `0x04`, `hx->addr` contiene anche i 16 bit alti (`b[4]<<24 | b[5]<<16`), ma nel pacchetto inviato vanno solo i 16 bit bassi di `addr` (`buf[1..2]`), mentre `data` contiene ancora `b[4..5]`. Riprodurre **esattamente** questo comportamento.
✅ Edge case del parser: `if ((*pos + hx->len + 4) >= fw->size) return -EINVAL;`. Sul file 1.20 l'ultimo record (`00 01 ff`, lunghezza 0) termina esattamente a fine file e il parser restituisce 0 alla chiamata successiva. Il porting deve replicare la condizione di terminazione.

### 4.3 `JUMPRAM` (0x08) — `dib0700_jumpram()` (riga 476)
```
Bulk OUT EP 0x01, 8 byte, timeout 1000 ms:
  08 00 00 00  70 00 00 00      (indirizzo 0x70000000, big-endian)
```
Poi `msleep(500)`. Infine `GET_VERSION`. Il dispositivo **non si ri-enumera** (`no_reconnect = 1`).

### 4.4 `SET_GPIO` (0x0C) — `dib0700_set_gpio()` (riga 108)
```
OUT bRequest=0x0C, data (3 byte) = { 0x0C, gpio, (dir<<7)|(val<<6) }
```
`gpio` è il valore enum di `dib07x0.h` (GPIO6=8, GPIO10=15). `dir`: 1 = uscita.

### 4.5 I²C "nuova" API (fw ≥ 1.20) — `dib0700_i2c_xfer_new()` (riga 158)
Bus selezionato: `bus_mode = 1` (frontend bus), `gen_mode = 0` (master I²C hardware).
Per ogni messaggio `i` di una transazione di `num` messaggi:
- `en_start = 1` se è il primo messaggio o se il messaggio non ha `I2C_M_NOSTART` (cioè repeated start)
- `en_stop = 1` solo sull'ultimo messaggio

**Scrittura (0x13):**
```
OUT bRequest=0x13 wValue=0 wIndex=0
data = { 0x13, addr7<<1, (start<<7)|(stop<<6)|(len & 0x3F), (gen_mode<<6)|(bus_mode<<4) = 0x10, payload[len] }
```
**Lettura (0x12):**
```
IN bRequest=0x12
wValue = (((start<<7)|(stop<<6)|(len & 0x3F)) << 8) | (addr7<<1)
wIndex = 0x10
wLength = len
```
✅ Limiti: la lunghezza è codificata su **6 bit**, quindi al massimo 63 byte per messaggio. Il buffer di stato `st->buf` è di 255 byte. Il demod usa al massimo 22 byte per scrittura (`i2c_wr_max`).
✅ Una tipica lettura di registro = 2 messaggi: scrittura dell'indirizzo del registro senza stop, poi lettura con stop (repeated start). In Linux questo pattern viene generato da `regmap`.
⚠️ Il driver legge un solo registro per transazione per il banco 2 del MN88472 (vedi HARDWARE.md).
⚠️ Nessun ACK/NAK esplicito viene restituito. [THOR] README (bug analogo sul bridge RTL2832) mostra che un bridge può "inghiottire" un NAK I²C mentre il trasferimento USB riesce. ❓ Non è noto se il DiB0700 segnali un NAK (stall? lunghezza corta?). [THOR] rende fatali i trasferimenti corti.

### 4.6 `SET_USB_XFER_LEN` (0x00) — `dib0700_set_usb_xfer_len()` (riga 128)
Solo se `fw_version >= 0x10201`:
```
OUT data = { 0x00, n_ts_packets >> 8, n_ts_packets & 0xFF }
```
Default Linux: `nb_packet_buffer_size = 21` pacchetti TS, cioè 3948 byte per trasferimento.
✅ **Misurato**: il firmware 1.20 riporta `ram = 0x00010200` < `0x10201`, quindi su questo dispositivo **`SET_USB_XFER_LEN` NON viene usato**. Linux usa allora buffer multipli di 512: `((188·21 + 94) / 512)·512 = 3584` byte per URB.

### 4.7 `ENABLE_VIDEO` (0x0F) — `dib0700_streaming_ctrl()` (riga 583)
```
OUT data (4 byte) = { 0x0F, onoff<<4, mode_byte, 0x00 }
mode_byte = 0x00 (disable_streaming_master_mode = 1 per Xbox)  |  channel_state
```
✅ Calcolo del canale: per Xbox l'endpoint configurato è `0x82`, che **non** è né 2 né 3. Il driver quindi registra *"endpoint number is not correct"* e usa `adap->id = 0`. Risultato: `channel_state` bit0, quindi **comando ON = `0F 10 01 00`** e **OFF = `0F 00 00 00`**.
⚠️ Il commento in `dib0700.h` dice che il secondo byte è "4MSB enable, 4LSB video mode (0 = MPEG2 188 byte)", quindi 0x10 = streaming abilitato in modalità MPEG-2 188 byte.

## 5. Streaming del Transport Stream

✅ Sequenza Linux all'avvio del primo feed (`dvb-usb-dvb.c:dvb_usb_ctrl_feed()`):
1. `streaming_ctrl(adap, 1)`: `SET_USB_XFER_LEN` (se supportato) seguito da `ENABLE_VIDEO` ON
2. sottomissione di tutte le URB bulk IN su EP 0x82

Allo stop dell'ultimo feed: kill delle URB, poi `ENABLE_VIDEO` OFF.

✅ Parametri URB ([UP] `DIB0700_DEFAULT_STREAMING_CONFIG`, `dib0700_download_firmware()`):
- 4 URB bulk
- dimensione buffer: 39480 B (default statico, = 210 × 188), **sovrascritta** dopo un download firmware: fw ≥ 0x10201 → `188 × 21 = 3948` B, altrimenti multipli di 512.
- ⚠️ Bug noto: 3948 non è multiplo di 512. [THOR] arrotonda a `roundup(3948, 512) = 4096` (*"prevents a final packet from overflowing"*). Su Windows conviene usare buffer multipli di `wMaxPacketSize`.
- ⚠️ Se il driver si ricarica a dispositivo già "caldo", la sovrascrittura non avviene e il buffer rimane di 39480 B.

✅ **Misurato su Windows (xbtprobe 0.2.0)**: con ENABLE_VIDEO `0F 10 01 00` seguito da letture bulk su EP 0x82 (16 × 28672 byte in volo), si ricevono pacchetti TS a 188 byte allineati sul sincronismo 0x47, a 21–25 Mbit/s (DVB-T) e circa 34 Mbit/s (DVB-T2), senza perdite di continuità.
✅ I dati ricevuti sono passati **così come sono** a `dvb_dmx_swfilter()` (`dvb-usb-urb.c:dvb_usb_data_complete()`): TS grezzo a 188 byte, nessuna intestazione proprietaria, nessun filtro PID hardware (filtraggio PID interamente software).
❓ Allineamento: non si sa se ogni trasferimento inizi con un sync byte `0x47`. `dvb_dmx_swfilter` risincronizza da solo; anche il driver Windows deve tollerare il disallineamento.

Banda: DVB-T2 a 8 MHz arriva a circa 50 Mbit/s (⚠️ valore teorico dello standard), ampiamente entro un bulk USB 2.0 HS.

## 6. Sequenza completa a livello di bus (riassunto)

```
1. GET_VERSION                      → fallisce ⇒ freddo
2. [freddo] N × bulk OUT EP1 record firmware; bulk OUT EP1 JUMPRAM 0x70000000; attesa 500 ms
3. GET_VERSION                      → fw_version (ramversion)
4. SET_GPIO GPIO6 out 0; 30 ms; GPIO6 out 1; 30 ms          (alimentazione FE)
5. SET_GPIO GPIO10 out 1; 30 ms; 0; 30 ms; 1; 30 ms          (reset demod)
6. I²C: probe MN88472 (0x1C reg 0xFF == 0x02; 0x1C reg 0x05 = 0x3E sleep)
7. I²C: probe TDA18250 (0x60 reg 0x00..0x02), standby
--- all'apertura del frontend ---
8. I²C: MN88472 init (+ download firmware demod se necessario), TS parallelo / clock fisso
9. I²C: TDA18250 init (HW init + calibrazione, attesa IRQ)
--- a ogni sintonizzazione ---
10. I²C: TDA18250 set_params, poi MN88472 registri delivery/bandwidth/IF, reset FSM
--- all'avvio dello streaming ---
11. SET_USB_XFER_LEN (fw ≥ 1.20.1); ENABLE_VIDEO 0F 10 01 00; bulk IN EP 0x82 continuo
```
Dettagli dei passi 6–10 in LINUX_DRIVER_ANALYSIS.md.

## 7. Lacune da colmare sperimentalmente

1. ✅ Descrittore USB completo: risolto nella Fase 0 (§1.1).
2. ✅ `GET_VERSION` a freddo: errore immediato (Fase 1).
3. ✅ `fw_version` = `0x00010200` (Fase 1).
4. ❓ Segnalazione degli errori/NAK I²C da parte del firmware.
5. ❓ Comportamento dopo suspend/resume o reset della porta (il firmware RAM è perso? Presumibilmente sì, ⚠️).
