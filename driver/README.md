# Driver BDA kernel — Xbox One Digital TV Tuner (045E:02D5) — v0.3.1 sperimentale

> ⚠️ **Codice kernel mai eseguito finora.** Compila senza warning con mingw-w64, ma un errore in un driver kernel provoca una **schermata blu**. Va provato **solo su una VM o un PC di test**, mai sulla macchina di lavoro. Nessuno script installa il driver: ogni passo è manuale (regola di progetto n. 10).

## Contenuto del pacchetto (`xboxtuner-driver-0.3.1.zip`)

| File | Ruolo |
|---|---|
| `xboxtuner.sys` | driver AVStream/BDA x64, **non firmato** |
| `xboxtuner.inf` | installazione: classe Media, due filtri BDA, copia del firmware del bridge |
| `dvb-usb-dib0700-1.20.fw` | firmware del bridge DiB0700 (licenza in `LICENSE.dib0700`) |
| `sign-test.ps1` | firma di **test** (certificato autofirmato, Inf2Cat, signtool) |

Il firmware del demodulatore `dvb-demod-mn88472-02.fw` **non è incluso** (licenza non chiarita). Usare lo stesso file già verificato con xbtprobe (2005 byte, SHA-256 `7c5f7cd2…94e`). Il driver ne controlla l'hash e rifiuta file sconosciuti.

## Preparazione della macchina di test (consigliata: VM)

1. VM Windows 10/11 x64, per esempio con VMware Workstation Pro (gratuito). Collegare il tuner alla VM con il passthrough USB (*VM → Removable Devices → Microsoft … → Connect*). In alternativa un PC di prova.
2. **Secure Boot disattivato** nel firmware della VM o del PC. Con Secure Boot attivo il test-signing è ignorato.
3. Installare il **WDK** (Windows Driver Kit). Servono solo `Inf2Cat.exe` e `signtool.exe`.
4. Attivare il test-signing da un prompt amministratore, poi riavviare:
   ```
   bcdedit /set testsigning on
   ```
   Dopo il riavvio compare la scritta "Modalità test" sul desktop.
5. Facoltativo ma utile: installare **DebugView** (Sysinternals) e attivare *Capture → Capture Kernel*, per vedere i messaggi `xboxtuner:` in tempo reale.

## Installazione (manuale)

1. Scompattare lo zip in una cartella, per esempio `C:\xboxtuner`.
2. PowerShell **come amministratore**:
   ```
   cd C:\xboxtuner
   Set-ExecutionPolicy -Scope Process Bypass
   .\sign-test.ps1
   ```
3. Copiare `dvb-demod-mn88472-02.fw` in `C:\Windows\System32\drivers\`.
4. Se il tuner è ancora associato a WinUSB per xbtprobe: Gestione dispositivi → dispositivo → *Disinstalla dispositivo*. Spuntare "elimina il driver" solo se si vuole togliere WinUSB.
5. Gestione dispositivi → dispositivo 045E:02D5 → *Aggiorna driver* → *Cerca il software del driver nel computer* → *Scegli da un elenco* → *Disco driver…* → `C:\xboxtuner\xboxtuner.inf`.

Esito atteso: in "Controller audio, video e giochi" compare **"Xbox One Digital TV Tuner (BDA, sperimentale)"** senza punto esclamativo. Il registro `C:\Windows\Temp\xboxtuner.log` contiene la sequenza: Add, Start, firmware DiB0700, chip id MN88472 0x02, TDA18250, "front-end pronto", "Start completato".

## Cosa provare, in ordine

1. **Avvio**: controllare `C:\Windows\Temp\xboxtuner.log`. Se Start fallisce, il log dice dove.
2. **GraphEdit / GraphStudioNext**: *Insert Filter* → "BDA Source Filters" deve elencare "Xbox One TV Tuner" e "BDA Receiver Components" deve elencare "Xbox One TV Capture".
3. **DVBViewer / ProgDVB / MediaPortal**: aggiungere il tuner come dispositivo **DVB-T** e fare una scansione su 470–694 MHz (8 MHz). Nel log ogni frequenza appare come `sintonia … kHz`, poi `AGGANCIATO` o `nessun aggancio`.
4. **RAI Mux B (626 MHz, DVB-T2)**: il driver prova prima DVB-T (fino a 2,5 s), poi DVB-T2. Dopo il primo aggancio ricorda il sistema per quella frequenza.

Da riportare: il file `xboxtuner.log` completo, il programma usato e cosa si vede (canali trovati, video sì/no, forza/qualità).

## Disinstallazione

```
pnputil /enum-drivers
pnputil /delete-driver oemNN.inf /uninstall
```
`oemNN.inf` è la voce con Provider "xboxtuner-bda". Per tornare a Windows normale: `bcdedit /set testsigning off` e riavvio.

## Come è fatto (sintesi)

| File | Contenuto |
|---|---|
| `device.c` | DriverEntry, PnP/power AVStream, init hardware (stessa sequenza di xbtprobe), thread di lavoro per sintonia e statistiche, streaming |
| `kusb.c` | URB WDM: control vendor EP0, bulk OUT 0x01, lettore continuo bulk IN 0x82 (16 × 28672 B) |
| `tuner_filter.c` | filtro BDA tuner: nodo RF + nodo COFDM, frequenza/banda, statistiche, change-sync, topologia via `bdasup.sys` |
| `capture_filter.c` | filtro BDA capture: pin TS (188 × 312 B per frame), processo AVStream dal ring buffer da 4 MB |
| `klog.c`, `kfw.c`, `guids.c` | log, lettura firmware, GUID |
| `../core/*` | logica dei chip verificata sul dispositivo in Fase 1 (stesso codice di xbtprobe) |

Decisioni e limiti: vedi [ADR-0001](../docs/adr/0001-kernel-bda-mingw-wdm.md) e [BDA_DESIGN.md](../BDA_DESIGN.md).

## Build (Linux)

```
make -C driver            # bin/xboxtuner.sys
make -C driver package    # bin/xboxtuner-driver-0.3.1.zip
```
Serve `mingw-w64` (x86_64), `python3` e `zip`. Non servono WDK né Visual Studio per compilare. Il WDK serve solo per la firma sulla macchina di test.
