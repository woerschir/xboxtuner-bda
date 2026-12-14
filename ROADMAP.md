# ROADMAP.md — Fasi, milestone, dipendenze e test

Principio guida: **validare ogni ipotesi in user mode prima di scrivere codice kernel**. Nessun driver sperimentale viene mai installato automaticamente.

## Fase 0 — Ricognizione sul dispositivo reale (nessun codice nuovo)
**Obiettivo:** chiudere le lacune ❓ che non richiedono sviluppo.
1. Su Windows, **senza installare alcun driver**: collegare il dispositivo e annotare Hardware ID, Compatible ID e stato in Gestione dispositivi.
2. Dump completo dei descrittori con **USBView** (WDK/Windows-driver-samples, sola lettura): configurazioni, interfacce, alt setting, endpoint (`bEndpointAddress`, `bmAttributes`, `wMaxPacketSize`, `bInterval`), stringhe.
3. Confermare che il dispositivo in prova sia il tuner Microsoft `045E:02D5` e **non** il prodotto Hauppauge "Digital TV Tuner for Xbox One", che è un dispositivo diverso e fuori ambito (HARDWARE.md §4.1).
4. (Consigliato) Su Linux con il driver upstream o [THOR]: catturare con `usbmon`/Wireshark una sessione completa (inserimento, firmware, scan DVB-T, sintonizzazione DVB-T2, streaming) come **traccia di riferimento**. Abilitare `dvb_usb_dib0700 debug=15`.
**Milestone M0:** HARDWARE.md §6 e USB_PROTOCOL.md §7 aggiornati con dati reali.
**Stato M0 (13 dic 2026):** ✅ punti 1–3 completati con `tools/xboxtuner-probe.ps1` (descrittori in USB_PROTOCOL.md §1.1). Il punto 4 (traccia di riferimento da Linux) è facoltativo e ancora da fare.

## Fase 1 — Banco di prova user-mode (WinUSB)
**Dipendenze:** M0. **Rischio di sistema:** basso (driver Microsoft firmato, associazione manuale e reversibile).
1. Nucleo `core/` in C portabile + `hal_winusb`.
2. Passi incrementali, ognuno verificato:
   1. `GET_VERSION` a freddo (atteso: errore) → download firmware → `GET_VERSION` (registrare la `ramversion`)
   2. GPIO6 / GPIO10
   3. I²C: lettura ID MN88472 (`0x1C:0xFF == 0x02`) e TDA18250 (`0x60:0x00..0x02`)
   4. Init MN88472 con firmware (parità OK) e init/calibrazione TDA18250 (IRQ 0x82, 0x81)
   5. Sintonizzazione DVB-T su un multiplex noto; lock
   6. `ENABLE_VIDEO` + lettura bulk EP 0x82, salvataggio `.ts`; verifica con un analizzatore TS (es. `tsduck`/`tsanalyze`): sync byte, continuity counter, PAT/PMT
   7. DVB-T2 (con PLP), poi DVB-C (opzionale)
3. Confronto byte-per-byte delle sequenze I²C con la traccia Linux della fase 0.
**Stato (13 dic 2026):** scritto `tools/xbtprobe` per i passi 2.1–2.3 (fino all'identificazione dei chip). Test unitari del nucleo superati.
**Risultato hardware (14 dic 2026, xbtprobe 0.1.0):** ✅ passi 2.1–2.3 riusciti al primo tentativo: freddo rilevato, firmware avviato (fw 1.20.0 = `0x10200`), GPIO ok, MN88472 (ID 0x02) e TDA18250BHN/M riconosciuti.
**Stato (14 dic 2026, xbtprobe 0.2.0):** scritti i passi 2.4–2.7 (solo DVB-T/T2):
- nucleo `core/mn88472.c` (firmware, set_frontend T/T2 con PLP, stato e statistiche), `core/tda18250.c` (init, calibrazione, set_params) e `core/frontend.c` (ordine di dvb-core);
- `core/ts_stats.c` (sincronismo, CC, TEI, PID) e `core/ts_sdt.c` (nomi dei servizi dalla SDT, con CRC) come verifica end-to-end senza strumenti esterni;
- comandi `probe`, `scan`, `tune` e `record` in `xbtprobe`;
- test unitari con un simulatore dei registri I²C superati.

**Risultato hardware (14 dic 2026, xbtprobe 0.2.0, scansione UHF 21–48):** ✅ passi 2.4–2.5 e 2.7 (DVB-T2). Firmware MN88472 caricato con parità ok, calibrazione TDA18250 ok. **15 multiplex agganciati**: 14 DVB-T (in circa 0,4 s) e 1 DVB-T2 (626 MHz, Rai Mux B, in 0,9 s, PLP automatico). Ricevuti 21–34 Mbit/s di TS valido, con la SDT decodificata (nomi dei canali) su tutti i multiplex e 0 errori CC salvo 1 caso all'avvio. **Passo 2.6 (14 dic 2026, xbtprobe 0.2.1):** ✅ registrazione DVB-T2 626 MHz (10 s, 40 MB, circa 36,7 Mbit/s a regime); l'utente conferma file `.ts` riproducibili in VLC, completi di audio e video. Anche il riavvio "a caldo" funziona (bridge già avviato, senza ricollegare).
Osservazione (⚠️ ipotesi): nei primi circa 2 s dopo l'aggancio DVB-T2 il flusso contiene pacchetti con TEI (6903) e discontinuità CC (1551), con PID casuali; poi il flusso è pulito (CC stabile da 3 s in poi). In parallelo il "segnale" sale da 0% a 68% e il CNR si stabilizza: probabile assestamento dell'AGC/FEC dopo il lock. I lettori scartano i pacchetti TEI. Da rivalutare nel driver (es. attendere la stabilità prima di dichiarare il lock, o scartare i TEI).
Anomalie (⚠️ ipotesi): (a) CNR DVB-T letto subito dopo l'aggancio spesso pari a 2.0 dB (registro probabilmente 0xFFFF, non ancora valido); in 0.2.1 lo rileggo dopo 2 s. (b) Su ch 48: 10152 byte scartati prima del sincronismo e 2 TEI, probabilmente dati residui all'avvio dello streaming.
Il firmware MN88472 è fornito dall'utente (2005 byte, SHA-256 `7c5f7cd2…cb94e`, copia da Armbian), mai ridistribuito.
**Milestone M1 ✅ raggiunta il 14 dic 2026:** file `.ts` riproducibile in VLC da DVB-T **e** DVB-T2, ottenuto su Windows.

## Fase 2 — Spike architetturale kernel
> **Stato (14 dic 2026):** su richiesta dell'utente le fasi 2–4 sono state scritte in un unico passo: `driver/` 0.3.0. Opzione **B** (URB WDM) decisa in [ADR-0001](docs/adr/0001-kernel-bda-mingw-wdm.md), perché KMDF non è disponibile nella toolchain mingw-w64. **⚠️ Codice mai eseguito**: le milestone M2–M4 restano da verificare sulla VM di test, nell'ordine sotto: caricamento sotto Driver Verifier, Start con log completo, sintonia da GraphStudioNext, poi le applicazioni. Se gli errori sono troppi, si ripiega sull'opzione SAT>IP user-mode.
**Dipendenze:** M1 (parziale: almeno fino al passo 1.2.3).
1. Ambiente: VM o PC dedicato, test-signing, KDNET, Driver Verifier.
2. Minidriver AVStream "vuoto" con un filtro BDA fittizio (riferimento: concetti di `avshws` e della documentazione BDA).
3. Verificare l'opzione **C** (KMDF miniport mode + `WdfUsbTargetDevice` sotto AVStream): selezione della configurazione, control transfer, continuous reader. Se fallisce o è fragile, ripiegare sull'opzione **B** (URB WDM).
4. Verificare la proprietà PLP nel `bdamedia.h` del WDK installato.
**Milestone M2:** decisione documentata (ADR) su B o C; il driver si carica e si scarica pulito sotto Driver Verifier.

## Fase 3 — Driver kernel: controllo del dispositivo
**Dipendenze:** M2.
1. Integrare `core/` con `hal_kernel`.
2. Start device: firmware bridge, GPIO, probe chip; stop/remove/surprise removal.
3. Interfaccia di debug temporanea (IOCTL privata o property set privato) per tuning e stato, testabile con un tool.
**Milestone M3:** sintonizzazione e lock DVB-T comandati dal driver kernel.

## Fase 4 — Driver kernel: BDA completo
**Dipendenze:** M3.
1. Filtro tuner (nodi, proprietà, change sync) e filtro di cattura (pin TS, processo AVStream).
2. Streaming continuo, gestione degli errori della pipe.
3. Statistiche di segnale.
4. Test con **GraphStudioNext** (grafo manuale), poi con il Microsoft DVB-T Network Provider.
**Milestone M4:** un grafo DirectShow BDA standard riproduce un canale DVB-T.

## Fase 5 — DVB-T2 e compatibilità applicazioni
**Dipendenze:** M4.
1. Strategia T/T2 (BDA_DESIGN.md §5), PLP.
2. Test con **DVBViewer**, **ProgDVB**, **MediaPortal**: scansione, cambio canale, registrazione lunga (≥ 2 h), EPG.
**Milestone M5:** scansione e visione stabile DVB-T e DVB-T2 in almeno due applicazioni.

## Fase 6 — Robustezza e rilascio
1. Power management (standby/resume, selective suspend), hot-plug ripetuto, più dispositivi contemporaneamente (⚠️ opzionale).
2. Driver Verifier esteso, test HLK applicabili (⚠️ quali test BDA HLK siano ancora disponibili va verificato).
3. Decisione su firma e distribuzione, revisione legale (licenza GPL, firmware).
**Milestone M6:** release candidate documentata.

## Procedure di test (trasversali)
| Livello | Test |
|---|---|
| Unità (`core/`) | parser firmware (checksum, 1610 record, indirizzo esteso), codifica dei comandi USB (vettori attesi da USB_PROTOCOL.md), calcoli NCO IF / PLL TDA18250 confrontati con l'implementazione Linux |
| Integrazione user-mode | sequenze I²C confrontate con la traccia Linux; lock; analisi TS |
| Kernel | Driver Verifier (standard + I/O verification), stress di plug/unplug, cambio canale in loop |
| Applicazioni | matrice applicazione × standard × operazione (scan, zap, rec, EPG) |
| Prestazioni | bitrate reale vs atteso, pacchetti persi (continuity counter), CPU |

## Diagramma delle dipendenze
```
F0 ─► F1 ─┬─► F2 ─► F3 ─► F4 ─► F5 ─► F6
          └────────(il nucleo core/ validato in F1 alimenta F3)
```
