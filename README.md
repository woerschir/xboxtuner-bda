# xboxtuner-bda

Driver **BDA open-source per Windows** (in progetto) per lo **Xbox One Digital TV Tuner** (USB `045E:02D5`), ottenuto portando la logica del driver Linux `dvb-usb-dib0700` + `mn88472` + `tda18250`.

> Progetto **non ufficiale**, non affiliato con Microsoft, Hauppauge, Panasonic, NXP o DiBcom. "Xbox" è un marchio di Microsoft.
>
> **Ambito:** solo il tuner a marchio Microsoft `045E:02D5`. Il "Digital TV Tuner for Xbox One" di **Hauppauge** è un prodotto diverso e **non** è oggetto di questo progetto (vedi [HARDWARE.md](HARDWARE.md) §4.1).

## Obiettivo
Permettere ad applicazioni BDA (DVBViewer, ProgDVB, MediaPortal e al grafo BDA standard di DirectShow) di rilevare il dispositivo, sintonizzare frequenze di TV digitale terrestre e ricevere il Transport Stream MPEG-2.

## Stato attuale: **M1 raggiunta; driver kernel BDA 0.3.0 scritto, da provare su VM di test**

| Area | Stato |
|---|---|
| Analisi driver Linux (upstream + fork thor2002ro) | ✅ completata |
| Identificazione hardware | ✅ dal codice (DiB0700 + MN88472 + TDA18250) |
| Fase 0 (misure sul dispositivo reale, sola lettura) | ✅ completata: 1 interfaccia vendor, endpoint bulk 0x01/0x81/0x82/0x83, High-Speed, nessun driver Windows presente |
| Protocollo USB | ✅ ricostruito dal codice; ❓ alcuni comportamenti da misurare |
| Architettura Windows | ✅ proposta (AVStream BDA + nucleo portabile, banco di prova WinUSB) |
| Fase 1 — banco di prova WinUSB | 🚧 `tools/xbtprobe` 0.1: firmware bridge, GPIO, identificazione chip — **✅ funzionante sull'hardware reale (14 dic 2026)**. xbtprobe 0.2: firmware demodulatore, sintonia DVB-T/T2, scansione — **✅ 15 multiplex ricevuti (14 DVB-T + 1 DVB-T2) sull'hardware reale**; registrazione `.ts` **✅ riprodotta in VLC (milestone M1 raggiunta)** |
| Driver kernel BDA | 🚧 `driver/` 0.3.0: AVStream + BDA (filtri tuner e capture), USB con URB WDM, auto DVB-T/T2. Compila con mingw-w64 senza warning; **⚠️ mai eseguito**: primo test su VM con test-signing ([driver/README.md](driver/README.md), [ADR-0001](docs/adr/0001-kernel-bda-mingw-wdm.md)) |
| DVB-T | supportato dal codice Linux |
| DVB-T2 | supportato dal codice Linux, con problemi riportati sul campo; in BDA è il punto più incerto |
| DVB-C | supportato dal codice Linux; implementato nel nucleo e nel plugin VLC 0.3.0 (**⚠️ mai provato su hardware**); non esposto dal driver BDA |

## Documenti
| File | Contenuto |
|---|---|
| [HARDWARE.md](HARDWARE.md) | Componenti confermati, indirizzi I²C, cristalli, firmware |
| [USB_PROTOCOL.md](USB_PROTOCOL.md) | Endpoint, comandi vendor, I²C tunnelizzato, firmware, streaming |
| [LINUX_DRIVER_ANALYSIS.md](LINUX_DRIVER_ANALYSIS.md) | File e funzioni Linux, sequenza completa dall'inserimento alla ricezione |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Architettura hardware e valutazione delle architetture Windows |
| [BDA_DESIGN.md](BDA_DESIGN.md) | Topologia BDA, moduli, flussi, DVB-T2 |
| [ROADMAP.md](ROADMAP.md) | Fasi, milestone, test |
| [RISKS.md](RISKS.md) | Rischi tecnici, licenze, informazioni mancanti |
| [driver/README.md](driver/README.md) | Driver kernel: preparazione VM, firma di test, installazione manuale, cosa provare |
| [docs/adr/0001-kernel-bda-mingw-wdm.md](docs/adr/0001-kernel-bda-mingw-wdm.md) | Decisione: AVStream + WDM/URB con mingw-w64 |

Convenzione: ✅ verificato · 🔶 riportato da terzi · ⚠️ ipotesi · ❓ sconosciuto.

## Struttura
| Percorso | Contenuto |
|---|---|
| `core/` | nucleo C portabile senza API di sistema: protocollo DiB0700, firmware, I²C, MN88472, TDA18250, analisi TS/SDT |
| `tools/xbtprobe/` | banco di prova Windows (WinUSB) + istruzioni |
| `tools/xboxtuner-probe.ps1` | script di sola lettura della Fase 0 |
| `tests/` | test unitari del nucleo (`make test`) |
| `firmware/` | firmware DiB0700 (licenza ISC) |

## Fonti analizzate
- Linux upstream `torvalds/linux` @ `e1a93c19183` — `drivers/media/usb/dvb-usb/`, `drivers/media/dvb-frontends/mn88472*`, `drivers/media/tuners/tda18250*`, `include/media/dvb-usb-ids.h`
- `thor2002ro/linux-dvb-drivers-fixes` @ `f4bd80ea8b8` — copie corrette dei moduli e firmware con hash SHA-256
- Documentazione Microsoft (`MicrosoftDocs/windows-driver-docs`, `microsoft/Windows-driver-samples`) e header pubblici BDA (mingw-w64)

## Licenza
Il codice è marcato **GPL-2.0-only** (scelta provvisoria, da confermare dal proprietario del progetto), perché la logica deriva da codice Linux GPL (vedi [RISKS.md](RISKS.md) §3). Il firmware DiB0700 è incluso con la sua licenza ISC ([firmware/README.md](firmware/README.md)); il firmware MN88472 **non** è incluso.

## Regole di sviluppo
1. Ogni passo hardware viene prima validato in user mode (WinUSB), poi portato nel kernel.
2. Nessun comando USB o specifica hardware inventati: ogni elemento deve rimandare a una fonte o a una misura.
3. Separare fatti verificati e ipotesi.
4. Nessuna installazione automatica di driver kernel sperimentali.
