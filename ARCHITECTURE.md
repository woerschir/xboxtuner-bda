# ARCHITECTURE.md — Architettura hardware e architettura Windows proposta

Legenda: ✅ verificato · 🔶 riportato · ⚠️ ipotesi/proposta · ❓ sconosciuto.

## 1. Architettura hardware (sintesi)

Dettagli completi in [HARDWARE.md](HARDWARE.md) e [USB_PROTOCOL.md](USB_PROTOCOL.md).

```
┌──────────────────────── Xbox One Digital TV Tuner (045E:02D5) ────────────────────────┐
│                                                                                        │
│  RF ─► TDA18250 (I²C 0x60, xtal 27 MHz) ─IF─► MN88472 (I²C 0x18/0x1A/0x1C, 20,5 MHz)  │
│                     ▲                                │ TS parallelo, clock fisso        │
│                     └──────── bus I²C "frontend" ────┤                                  │
│                                                      ▼                                  │
│                         DiB0700 (firmware RAM 1.20, GPIO6 = alim. FE, GPIO10 = reset)   │
│                           EP0 vendor ctrl · EP 0x01 bulk OUT (fw) · EP 0x82 bulk IN (TS) │
└──────────────────────────────────────────┬─────────────────────────────────────────────┘
                                           │ USB 2.0 High-Speed (obbligatorio)
                                         Host
```

Punti chiave per il porting:
1. ✅ **Due firmware**: il bridge (via USB, a ogni accensione) e il demodulatore (via I²C, a ogni power-up del demod).
2. ✅ **Tutto il controllo passa da EP0**: GPIO e I²C sono tunnelizzati in richieste vendor. Non esiste un accesso diretto ai chip.
3. ✅ **Il TS è grezzo** su bulk IN, senza filtro PID hardware: l'host riceve l'intero multiplex (fino a ~50 Mbit/s in DVB-T2, ⚠️ valore teorico).
4. ✅ La logica "intelligente" (sequenze di registri, attese IRQ del tuner, calcolo PLL, lock) è **interamente lato host**: va riscritta per Windows.

## 2. Architettura del driver Linux (riferimento)

```
 app (tvheadend, …) ─► /dev/dvb/adapterN/{frontend0,demux0,dvr0}
                          │
                 dvb-core (dvb_frontend thread, dvb_demux software)
                          │
     dvb-usb (v1) framework: probe, firmware, I²C adapter, URB streaming
                          │
           dib0700 (bridge)  ──I²C adapter──►  mn88472 (i2c_driver) + tda18250 (i2c_driver)
```

Equivalenze concettuali Linux → Windows:

| Linux | Windows BDA |
|---|---|
| `dvb_frontend` + `FE_SET_FRONTEND` | Nodi BDA *RF Tuner* + *Demodulator* in un filtro tuner; proprietà `KSPROPSETID_BdaFrequencyFilter`, `KSPROPSETID_BdaDigitalDemodulator`; applicazione tramite `KSMETHOD_BDA_COMMIT_CHANGES` |
| `FE_READ_STATUS` / DVBv5 stats | `KSPROPSETID_BdaSignalStats` (`SIGNAL_STRENGTH`, `SIGNAL_QUALITY`, `SIGNAL_PRESENT`, `SIGNAL_LOCKED`) |
| `dvb_demux` (software) | MPEG-2 Demultiplexer di DirectShow (in user mode, fornito da Windows) |
| `dvr0` | Pin di output TS con formato `KSDATAFORMAT_SUBTYPE_BDA_MPEG2_TRANSPORT` |
| `i2c_adapter` | Livello I²C interno al driver (nessun equivalente di sistema necessario) |
| `request_firmware` | Lettura del file dal Driver Store a `PASSIVE_LEVEL` |

## 3. Valutazione delle architetture Windows

### 3.1 Fatti verificati dalla documentazione Microsoft
- ✅ *"BDA minidrivers are AVStream minidrivers"* che girano sotto `ks.sys` ([Broadcast Driver Architecture Minidrivers](https://learn.microsoft.com/en-us/windows-hardware/drivers/stream/broadcast-driver-architecture-minidrivers)).
- ✅ Il `DriverEntry` di un minidriver BDA chiama `KsInitializeDriver`; con la libreria di supporto `bdasup.lib` si usano `BdaCreateFilterFactory`, `BdaInitFilter` e simili ([Initializing a BDA Minidriver](https://learn.microsoft.com/en-us/windows-hardware/drivers/stream/initializing-a-bda-minidriver), [BdaInitFilter](https://learn.microsoft.com/windows-hardware/drivers/ddi/bdasup/nf-bdasup-bdainitfilter)).
- ✅ Il campione BDA ufficiale (`Swtuner`) risale al **WDK 7600** (Windows 7). Nel repository attuale `microsoft/Windows-driver-samples` **non esiste alcun campione BDA** (verificato elencando l'albero). I campioni AVStream presenti (`avshws`, `avssamp`, `avscamera`) sono progetti di tipo **WDM** (verificato nei `.vcxproj`: `<DriverType>WDM</DriverType>`).
- ✅ KMDF può essere usato in **"miniport mode"** sotto un port driver che possiede la dispatch table: `WdfDriverInitNoDispatchOverride` + `WdfDeviceMiniportCreate`, senza code I/O né oggetti interrupt ([Creating KMDF Miniport Drivers](https://learn.microsoft.com/windows-hardware/drivers/wdf/creating-kmdf-miniport-drivers)).
- ❓ La documentazione AVStream/BDA **non menziona KMDF** (verificato con grep sull'intera cartella `stream/` del repository `MicrosoftDocs/windows-driver-docs`). L'uso di KMDF miniport mode sotto AVStream è un pattern diffuso nella pratica, ma **non documentato ufficialmente per AVStream**: ⚠️ da validare con un prototipo.

### 3.2 Opzioni

| # | Architettura | Pro | Contro | Verdetto |
|---|---|---|---|---|
| A | **Solo KMDF** (driver di funzione USB) | Modello moderno, USB facile | **Non è un driver BDA**: le applicazioni BDA non lo vedono. Servirebbe comunque un livello KS. | ❌ insufficiente da solo |
| B | **AVStream BDA minidriver con USB in WDM** (URB costruite a mano verso il PDO/lower device) | Modello documentato e uguale ai campioni Microsoft; un solo binario | Gestione URB/IRP manuale, più codice e più rischi (cancellazione, PnP, power) | ✅ **sicuramente fattibile** |
| C | **AVStream BDA + KMDF in miniport mode** per gli oggetti USB (`WdfUsbTargetDevice`, `WdfUsbTargetPipe`, continuous reader) | Codice USB molto più semplice e robusto | Combinazione non documentata per AVStream; ⚠️ restrizioni del miniport mode (niente code I/O) | ⚠️ **preferibile se lo spike (ROADMAP fase 2) la valida** |
| D | **Due driver**: KMDF function driver USB + driver AVStream BDA che comunica via interfaccia/IOCTL interni | Separazione netta | Doppia installazione, interfaccia interna da progettare, sincronizzazione PnP complessa | ⚠️ solo se B/C falliscono |
| E | **User mode WinUSB** + programma o plugin applicativo (non BDA) | Nessun rischio kernel, sviluppo rapido, debug semplice; 🔶 un approccio simile (WinUSB + "Dev_UsbDirect" in AltDVB) è riportato funzionante su un forum, ma non è verificato | **Non soddisfa l'obiettivo BDA** (DVBViewer/MediaPortal non lo vedono senza plugin specifici) | ✅ **ottimo come banco di prova e strumento di validazione del protocollo** (fase 1) |
| F | Stream class (`stream.sys`) | — | Obsoleto, sostituito da AVStream | ❌ |
| G | Rendere un bridge utente-mode visibile come BDA (es. "virtual BDA" con driver kernel minimo) | — | Complessità alta, prestazioni e latenza | ❌ per ora |

### 3.3 Raccomandazione

**Percorso in due stadi, con un nucleo di protocollo portabile condiviso:**

1. **Stadio 1 — banco di prova user-mode (WinUSB, opzione E).**
   Un eseguibile C/C++ che implementa l'intera catena: firmware bridge, GPIO, I²C, MN88472, TDA18250, lock, cattura del TS su file `.ts`. Valida **ogni** ipotesi del protocollo senza scrivere codice kernel e senza installare driver sperimentali (WinUSB è un driver Microsoft firmato; l'associazione al dispositivo è manuale e reversibile).
2. **Stadio 2 — minidriver BDA AVStream (opzione C, con ripiego sull'opzione B).**
   Riusa il nucleo validato nello stadio 1.

Nucleo portabile (stesso codice C in user mode e in kernel):

```
 ┌──────────────────────────── core/ (C puro, nessuna API OS) ────────────────────────────┐
 │  fw_dib0700   : parser record + sequenza download/JUMPRAM                             │
 │  dib0700      : comandi vendor (GET_VERSION, SET_GPIO, I²C new API, XFER_LEN, VIDEO)   │
 │  i2c_bus      : transazioni (write, write+read con repeated start), limiti 63 B        │
 │  mn88472      : probe, init+fw, set_frontend, read_status/stats, sleep                 │
 │  tda18250     : probe, init/cal, set_params, agc, pll, sleep                           │
 │  frontend     : orchestrazione (power/reset GPIO, ordine tuner→demod, lock polling)    │
 └──────────────▲────────────────────────────────────────────────────────▲────────────────┘
                │ interfaccia HAL (ctrl_in/out, bulk_out, delay_ms, log, load_file)        │
     ┌──────────┴─────────┐                                    ┌─────────┴───────────┐
     │ hal_winusb (user)  │                                    │ hal_kernel (WDM o   │
     │ + tool di test     │                                    │ KMDF miniport)      │
     └────────────────────┘                                    └─────────────────────┘
```

⚠️ Questa scelta implica decisioni di licenza (il nucleo deriva dalla logica di codice GPL): vedi [RISKS.md](RISKS.md) §3.

## 4. Architettura del driver BDA (sintesi)

Dettagli in [BDA_DESIGN.md](BDA_DESIGN.md).

```
 App BDA (DVBViewer, ProgDVB, MediaPortal…)
   │ DirectShow: Network Provider ─► [BDA Tuner filter] ─► [BDA Capture/Receiver filter] ─► MPEG-2 Demux/TIF
   │                                   (nodi RF tuner + demod)      (pin output TS 188 B)
 ──┼──────────────────────────────── kernel ───────────────────────────────────────────────
   ▼
 xboxtuner.sys (AVStream minidriver + bdasup)
   ├── Device: PnP start → firmware DiB0700 → GPIO → probe chip
   ├── Tuner filter: proprietà frequenza/banda, demod, stats; COMMIT_CHANGES → core/frontend.tune()
   ├── Capture filter: pin TS, processo AVStream alimentato dal lettore bulk EP 0x82
   └── core/ + hal_kernel (USB)
 ──────────────────────────────────────────────────────────────────────────────────────────
 usbhub3 (✅ misurato: una sola interfaccia vendor, quindi niente usbccgp; il driver si associa al dispositivo intero)
```

## 5. Vincoli trasversali
- USB 2.0 High-Speed obbligatorio (✅ codice Linux).
- Tutte le operazioni I²C e le attese (fino a ~1 s per sintonizzazione) a `PASSIVE_LEVEL`.
- Firmware caricati da file a `PASSIVE_LEVEL`. Il firmware MN88472 ha licenza incerta (RISKS.md).
- Firma del driver: test-signing in sviluppo; la distribuzione pubblica richiede la firma Microsoft (RISKS.md).
