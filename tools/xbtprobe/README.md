# xbtprobe — banco di prova Fase 1 (user mode, WinUSB)

Programma da riga di comando che ripete su Windows i primi passi del driver Linux per lo **Xbox One Digital TV Tuner a marchio Microsoft (`045E:02D5`)**:

1. `GET_VERSION` del bridge DiB0700 (a freddo è atteso un errore)
2. caricamento del firmware `dvb-usb-dib0700-1.20.fw` + avvio (`JUMPRAM`) + `GET_VERSION`
3. sequenza GPIO (alimentazione front-end, reset del demodulatore)
4. identificazione del demodulatore **MN88472** via I²C, poi messa in sleep (come fa Linux)
5. identificazione del tuner **TDA18250** via I²C

Il programma **non** sintonizza canali e **non** avvia lo streaming: arriverà nei passi successivi.

## Cosa serve
- Il tuner collegato, possibilmente **direttamente** a una porta USB del PC o a un hub alimentato (il dispositivo dichiara 500 mA).
- La cartella del pacchetto con `xbtprobe.exe`, `dvb-usb-dib0700-1.20.fw` e `LICENSE.dib0700`.
- Il driver **WinUSB** associato al tuner (vedi sotto). WinUSB è un driver Microsoft già presente in Windows e firmato: non serve test-signing.

## 1. Associare WinUSB al tuner (manuale, reversibile)

Procedura documentata da Microsoft ([WinUSB installation](https://learn.microsoft.com/windows-hardware/drivers/usbcon/winusb-installation)):

1. Apri **Gestione dispositivi** (tasto destro su Start → Gestione dispositivi).
2. Trova **Xbox USB Tuner**. Senza driver compare con il triangolo giallo, di solito in "Altri dispositivi".
3. Tasto destro → **Aggiorna driver**.
4. **Cerca il software del driver nel computer**.
5. **Scegli manualmente da un elenco di driver disponibili nel computer**.
6. Nell'elenco delle classi scegli **Dispositivi USB (Universal Serial Bus)** → Avanti.
7. Produttore e modello: **WinUsb Device** → Avanti.
8. Windows avvisa che il driver potrebbe non essere compatibile: conferma con **Sì**.
9. Il dispositivo deve ora comparire sotto "Dispositivi USB (Universal Serial Bus)" come **WinUsb Device**, senza triangolo giallo.

Se la classe "Dispositivi USB (Universal Serial Bus)" non compare al punto 6, **fermati** e segnalalo: servirà un altro metodo (Zadig o un INF dedicato).

### Come tornare indietro
Gestione dispositivi → tasto destro su **WinUsb Device** → **Disinstalla dispositivo** → scollega e ricollega il tuner. Torna allo stato iniziale, "senza driver" (codice 28).
(Non spuntare "elimina il driver": `winusb.inf` è un driver di sistema condiviso con altri dispositivi.)

## 2. Eseguire il test
1. **Scollega e ricollega** il tuner subito prima del test, così il bridge riparte "freddo".
2. Doppio clic su `xbtprobe.exe` (oppure da un prompt: `xbtprobe.exe`). Se compare SmartScreen: "Ulteriori informazioni" → "Esegui comunque".
3. A fine esecuzione trovi `xbtprobe-log.txt` nella stessa cartella. **Inviami il file completo.**

Durante l'esecuzione il programma accede **solo** al tuner `045E:02D5` e non modifica nient'altro nel sistema.

## Interpretazione rapida
| Messaggio | Significato |
|---|---|
| `dispositivo non trovato` | tuner scollegato o ID diverso |
| `non apribile con WinUSB` | WinUSB non è associato: ripetere la sezione 1 |
| `[1] ... FREDDO` | normale al primo avvio |
| `[2] firmware avviato: ... ram(fw)=0x000102xx` | il firmware del bridge funziona |
| `[4] ... MN88472 riconosciuto` | il bus I²C funziona e il demodulatore risponde |
| `[5] ... TDA18250xHN/M riconosciuto` | il tuner risponde |

## Compilazione (sviluppatori)
Da Linux con mingw-w64 (è così che è stato prodotto il binario in `bin/`):
```bash
make -C tools/xbtprobe
```
Il binario non è firmato con Authenticode. Lo si può ricompilare dai sorgenti in `core/` e `tools/xbtprobe/`.

## Licenza
Il codice deriva dalla logica dei driver Linux (GPL-2.0), quindi è distribuito come **GPL-2.0-only** (decisione provvisoria, vedi `RISKS.md` §3). Il firmware DiB0700 è © 2009 DiBcom, ridistribuibile secondo `LICENSE.dib0700` (ISC); è identico, per SHA-256, alla copia in linux-firmware.
