# BDA_DESIGN.md — Progetto del driver Windows BDA

Stato del documento: **proposta di progetto, nessun codice scritto**.
Legenda: ✅ verificato (codice Linux o documentazione/header Microsoft) · ⚠️ proposta/ipotesi · ❓ da verificare.

> **Implementazione:** `driver/` 0.3.0 segue questo progetto con queste differenze:
> - due filtri, come §2;
> - file `device.c`, `kusb.c`, `tuner_filter.c`, `capture_filter.c`;
> - rilevamento T/T2 con la strategia 1 di §5, più l'id 12 sperimentale per il PLP;
> - forza in percentuale, non in mdB (vedi [ADR-0001](docs/adr/0001-kernel-bda-mingw-wdm.md));
> - log su DbgPrintEx + `%SystemRoot%\Temp\xboxtuner.log` invece di WPP.

## 1. Obiettivi e non-obiettivi

**Obiettivi**
- Esporre il dispositivo 045E:02D5 come sintonizzatore **BDA DVB-T** (poi DVB-T2, poi eventualmente DVB-C) utilizzabile da DVBViewer, ProgDVB, MediaPortal e dal grafo BDA standard di DirectShow.
- Fornire il Transport Stream MPEG-2 completo e statistiche di segnale.

**Non-obiettivi (per ora)**
- Telecomando (il dispositivo non lo usa).
- Filtro PID hardware (non esiste).
- Supporto ATSC (il demodulatore non lo supporta).
- Modalità USB 1.1.

## 2. Topologia dei filtri

Proposta a **due filtri**, lo schema classico dei sintonizzatori BDA con dispositivo di cattura separato. ⚠️ Va confermato che le applicazioni target lo gestiscano. In alternativa si può usare un filtro unico con pin di output TS.

### 2.1 Filtro 1 — "Xbox One TV Tuner" (categoria `KSCATEGORY_BDA_NETWORK_TUNER`)
```
 [Pin input: Antenna]  ─► Nodo RF Tuner ─► Nodo Demodulator ─► [Pin output: Transport]
   (medium/format BDA                                          (KSDATAFORMAT_TYPE_STREAM /
    antenna)                                                    SUBTYPE_BDA_MPEG2_TRANSPORT)
```
- **Nodo RF Tuner** — proprietà `KSPROPSETID_BdaFrequencyFilter`: `KSPROPERTY_BDA_RF_TUNER_FREQUENCY`, `..._FREQUENCY_MULTIPLIER`, `..._BANDWIDTH`, `..._RANGE` (n/a).
  Statistiche `KSPROPSETID_BdaSignalStats`: `SIGNAL_STRENGTH`, `SIGNAL_PRESENT`.
- **Nodo Demodulator** — proprietà `KSPROPSETID_BdaDigitalDemodulator`: `MODULATION_TYPE`, `INNER_FEC_*`, `GUARD_INTERVAL`, `TRANSMISSION_MODE`, `SPECTRAL_INVERSION` (✅ presenti nell'enum `KSPROPERTY_BDA_DIGITAL_DEMODULATOR` di `bdamedia.h`, mingw-w64).
  Statistiche: `SIGNAL_LOCKED`, `SIGNAL_QUALITY`.
  Per DVB-T2: PLP, vedi §5.
- **Metodi** `KSMETHODSETID_BdaChangeSync` (`START_CHANGES`, `CHECK_CHANGES`, `COMMIT_CHANGES`, `GET_CHANGE_STATE`), gestiti via `bdasup` (`BdaStartChanges`, `BdaCommitChanges`…), e `KSMETHODSETID_BdaDeviceConfiguration` (`CREATE_PIN_FACTORY`, `CREATE_TOPOLOGY`).

### 2.2 Filtro 2 — "Xbox One TV Capture" (categoria `KSCATEGORY_BDA_RECEIVER_COMPONENT`)
```
 [Pin input: Transport] ─► [Pin output: MPEG-2 TS]
```
- Il pin di output trasporta pacchetti da 188 byte, con formato specificato da `KS_DATARANGE_BDA_TRANSPORT` / `BDA_TRANSPORT_INFO` (✅ struttura in `bdamedia.h`).
- Il **processo AVStream** (pin-centric) copia nei frame KS i dati dal lettore bulk EP 0x82.
- La connessione tra i due filtri usa un **medium** comune (stesso GUID e istanza) per far sì che il grafo li colleghi automaticamente.

⚠️ Alternativa da valutare nella fase 4 del ROADMAP: filtro unico (tuner + output TS). È più semplice, ma alcune applicazioni si aspettano il filtro di cattura separato.

## 3. Componenti del driver (modulari)

| Modulo | Responsabilità | Origine della logica |
|---|---|---|
| `driver.c` | `DriverEntry`, `KsInitializeDriver` con `KSDEVICE_DESCRIPTOR`, (opz.) `WdfDriverCreate` in miniport mode | WDK |
| `device.c` | `Add/Start/Stop/Remove`, power: avvio firmware bridge, sequenza GPIO, probe chip, creazione filter factory (`BdaCreateFilterFactory`) | `dib0700_probe`, `xbox_one_attach` |
| `usb_hal_*.c` | Trasporto USB: control vendor IN/OUT su EP0, bulk OUT EP 0x01, lettore continuo bulk IN EP 0x82 | `dib0700_core.c`, `usb-urb.c` |
| `core/dib0700.c` | Comandi del bridge (GET_VERSION, SET_GPIO, NEW_I2C_*, SET_USB_XFER_LEN, ENABLE_VIDEO) | `dib0700_core.c` |
| `core/fw_loader.c` | Parser record e download firmware del bridge; caricamento file firmware | `dvb_usb_get_hexline`, `dib0700_download_firmware` |
| `core/i2c.c` | Transazioni I²C, mutex del bus, limiti di lunghezza, verifica delle lunghezze | `dib0700_i2c_xfer_new` |
| `core/mn88472.c` | Demodulatore | `mn88472.c` ([THOR] come riferimento comportamentale) |
| `core/tda18250.c` | Tuner | `tda18250.c` |
| `core/frontend.c` | API `fe_init/fe_sleep/fe_tune(params)/fe_status(stats)`, ordine tuner→demod, lock polling, rilevamento T/T2 | `dvb_frontend` (solo concetti) |
| `filter_tuner.c` | Tabelle KS (pin, nodi, proprietà), handler proprietà → stato "pending"; `COMMIT_CHANGES` → `fe_tune` | WDK `bdasup` |
| `filter_capture.c` | Pin TS, processo AVStream, ring buffer | WDK |
| `stats.c` | Conversione delle statistiche MN88472 nelle unità BDA (strength in mdB, quality 0–100) | ⚠️ mappatura euristica |

## 4. Flussi principali

### 4.1 Avvio dispositivo (`IRP_MN_START_DEVICE` → `KSDEVICE_DISPATCH.Start`)
1. Selezione della configurazione USB e apertura delle pipe (❓ verificare il numero di interfacce).
2. `GET_VERSION`: se fallisce, download di `dvb-usb-dib0700-1.20.fw` + `JUMPRAM` + 500 ms. Poi di nuovo `GET_VERSION` → `fw_version`.
3. Sequenza GPIO (6 e 10) con le attese di 30 ms.
4. Probe MN88472 (ID 0x02, poi sleep) e TDA18250 (ID, poi standby).
5. Creazione delle filter factory.

### 4.2 Sintonizzazione
1. Il network provider imposta frequenza (kHz × moltiplicatore) e banda (MHz) sul nodo tuner, ed eventualmente i parametri sul nodo demod.
2. `COMMIT_CHANGES`, in un thread di lavoro a `PASSIVE_LEVEL`:
   - se il frontend è spento: `mn88472_init` (con firmware demod) e `tda18250_init`
   - `fe_tune()`: `tda18250_set_params()` (fino a ~2 × 500 ms di attesa IRQ nel caso peggiore + 40 ms), poi i registri MN88472 e il reset FSM
3. Il lock viene letto a richiesta (`SIGNAL_LOCKED`) o da un timer di polling. Linux suggerisce `min_delay_ms = 1000` prima di valutare il lock.
4. ⚠️ Rilevamento DVB-T vs DVB-T2: vedi §5.

### 4.3 Streaming
1. Transizione del pin di cattura a `KSSTATE_RUN`: `SET_USB_XFER_LEN(n)` (se fw ≥ 0x10201), `ENABLE_VIDEO 0F 10 01 00`, avvio del lettore continuo (≥4 richieste in coda, buffer multiplo di 512 B, ⚠️ ad es. 47 × 188 × k allineato a 512, da tarare).
2. Completamento delle letture: copia nel ring buffer, poi `KsPinAttemptProcessing`.
3. `KSSTATE_STOP`: cancellazione delle letture, poi `ENABLE_VIDEO 0F 00 00 00`.
4. Errori della pipe (STALL ecc.): reset della pipe e riavvio, come la logica di recupero di [THOR] `usb-urb.c`.

### 4.4 Power / rimozione
- `D3`/sleep: `mn88472_sleep`, `tda18250_sleep`. ❓ Il firmware del bridge sopravvive a una sospensione selettiva USB? ⚠️ Probabilmente no: va ricaricato e va ripetuta la sequenza GPIO.
- Surprise removal: cancellazione di tutte le richieste, poi rilascio delle risorse (rispettare l'ordine, lezione di [THOR]).

## 5. DVB-T2 in BDA — punto aperto principale

Fatti:
- ✅ Il MN88472 ha bisogno di conoscere il sistema (`b2[0x03]`: 0x02 = T, 0x03 = T2) e, per T2, il PLP ID (`b2[0x32]`).
- ✅ Gli header pubblici (`bdaiface.h` di mingw-w64) definiscono `IBDA_DigitalDemodulator3` con `put_PLPNumber`/`get_PLPNumber` e `put_SignalTimeouts`. `bdatypes.h` definisce `BDA_PLP_ID_NOT_SET = -1`.
- ❓ L'enum `KSPROPERTY_BDA_DIGITAL_DEMODULATOR` di mingw-w64 termina con `KSPROPERTY_BDA_SIGNALTIMEOUTS` e **non contiene** una proprietà PLP. ⚠️ Si ipotizza che il `bdamedia.h` del WDK definisca `KSPROPERTY_BDA_PLP_NUMBER` dopo `SIGNALTIMEOUTS`. **Va verificato sull'header ufficiale del WDK.**
- ❓ La documentazione Microsoft pubblica (cartella `stream/`) non contiene alcuna menzione di "DVB-T2" o "PLP" (verificato con grep).
- ❓ Non esiste un valore `BDA_MOD_*` specifico per DVB-T2 (✅ enum `ModulationType` in `bdatypes.h`): il sistema T/T2 non si esprime con la sola modulazione.

Strategie possibili (da decidere dopo la fase 3):
1. **Rilevamento automatico nel driver**: tentativo in T2 con PLP "primo disponibile", poi ripiego su T (o viceversa, in base all'esito). Costo: tempo di sintonizzazione più lungo. ⚠️ Molti driver commerciali fanno così (non verificato).
2. **Proprietà PLP standard** (se confermata nel WDK) + rilevamento automatico T/T2.
3. **Property set privato** (GUID proprio) per sistema e PLP, documentato per gli sviluppatori delle applicazioni. Utile come estensione, non sufficiente da solo.

## 6. Mappatura delle statistiche

| BDA | Sorgente MN88472 | Nota |
|---|---|---|
| `SIGNAL_LOCKED` | T: `b0[0x7F]&0x0F ≥ 9`; T2: `b2[0x92]&0x0F ≥ 0x0D` | ✅ soglie Linux; [THOR] aggiunge controlli anti falso lock |
| `SIGNAL_PRESENT` | stato ≥ CARRIER | |
| `SIGNAL_QUALITY` (0–100) | da CNR (dB) e/o errori di blocco | ⚠️ formula da definire |
| `SIGNAL_STRENGTH` (mdB) | `b2[0x8E..0x8F]`, scala **relativa** | ⚠️ non calibrato in dBm: va documentato come approssimazione |

## 7. Installazione (INF)
- Classe `Media`, categorie BDA registrate tramite `KSCATEGORY_BDA_NETWORK_TUNER` / `KSCATEGORY_BDA_RECEIVER_COMPONENT` (interfacce registrate da AVStream secondo i descrittori).
- `CopyFiles` del firmware DiB0700 nel Driver Store (licenza permissiva). Il firmware MN88472 **non** va incluso finché la licenza non è chiarita: si fornirà uno script di estrazione o le istruzioni per l'utente (RISKS.md).
- Installazione **sempre manuale** (Device Manager → "Aggiorna driver" → "Sfoglia"), su macchina di test con test-signing attivo. Nessuna installazione automatica (regola di progetto n. 10).

## 8. Diagnostica
- WPP tracing (o ETW TraceLogging) con livelli per USB, I²C, firmware, tuning, streaming.
- Contatori: byte TS ricevuti, letture fallite, risincronizzazioni (sync byte 0x47), errori I²C.
- Strumento user-mode (stadio 1) riusabile per confrontare le sequenze I²C con i trace Linux (`dvb_usb_dib0700 debug=…`, dynamic debug).
