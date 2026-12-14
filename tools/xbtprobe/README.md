# xbtprobe 0.2 — banco di prova Fase 2 (user mode, WinUSB)

Programma da riga di comando che ripete su Windows la sequenza del driver Linux per lo **Xbox One Digital TV Tuner a marchio Microsoft (`045E:02D5`)**. In questa versione arriva fino alla **sintonia DVB-T/DVB-T2** e alla **registrazione del flusso MPEG-TS** in un file `.ts`.

Non installa nulla e non è un driver: usa WinUSB, il driver generico Microsoft. Le applicazioni TV (DVBViewer, ProgDVB…) **non** vedono ancora il tuner: per quello servirà il driver BDA.

## Cosa serve
1. Il tuner collegato a una porta USB del PC o a un hub alimentato, con l'**antenna** collegata.
2. **WinUSB associato** al tuner: già fatto per la Fase 1. Se serve rifarlo, vedi la sezione "Associare WinUSB" più sotto.
3. Nella stessa cartella di `xbtprobe.exe`:
   - `dvb-usb-dib0700-1.20.fw`: incluso nel pacchetto;
   - **`dvb-demod-mn88472-02.fw`: NON incluso, da copiare tu** (vedi la sezione seguente).

## Firmware del demodulatore
La licenza del firmware del demodulatore Panasonic MN88472 non è chiara, quindi il progetto non lo distribuisce. Il file va chiamato esattamente **`dvb-demod-mn88472-02.fw`** e copiato accanto a `xbtprobe.exe`.

Il programma calcola lo SHA-256 del file e accetta solo le versioni note:

| Byte | SHA-256 | Origine | Stato |
|---|---|---|---|
| 2005 | `7c5f7cd2675d0c69cae61bc4f0a442d9a0f7907fdc16fbd4c2ca34ab6c8cb94e` | Palosaari "latest" (driver 151102); la stessa copia è in Armbian e nel repository thor2002ro | **consigliata** |
| 2012 | `7be4b8304b5fbf5330b7565b82a7bbc16c46850278782c639643056c2e9c6196` | repository LibreELEC `dvb-firmware` | accettata, mai provata |

Con un file diverso il programma si ferma senza caricarlo.

## Uso
**Prima di ogni prova, scollega e ricollega il tuner.**

### Con doppio clic: menu
```
1) Prova di avvio completa (nessuna sintonia)
2) Scansione canali UHF 21-48
3) Sintonizza una frequenza e mostra il segnale
4) Registra una frequenza in un file .ts
```

### Da prompt dei comandi
```bat
xbtprobe probe
xbtprobe scan                 (DVB-T, poi DVB-T2 sui canali senza aggancio)
xbtprobe scan t2              (solo DVB-T2)
xbtprobe tune 626 t2 30       (626 MHz, DVB-T2, 30 secondi di monitoraggio)
xbtprobe record 626 t2 60     (registra 60 s in xbt-626MHz.ts)
xbtprobe record 482 auto 30 C:\temp\prova.ts
```
Il sistema `auto` prova prima DVB-T (fino a 2,5 s), poi DVB-T2 (fino a 4 s). La banda è sempre 8 MHz. In DVB-T2 si usa il primo PLP; un numero di PLP diverso si può indicare come ultimo argomento. **Ctrl+C** interrompe una scansione o una registrazione in modo pulito.

Ogni esecuzione sovrascrive `xbtprobe-log.txt` nella cartella del programma. **Inviami il log**: per la scansione basta quello.

## Cosa aspettarsi
| Fase | Messaggio atteso |
|---|---|
| [1] bridge | `firmware avviato (1610 record) ... ram(fw)=0x00010200` |
| [3] chip | `MN88472: chip id 0x02 ok`, `TDA18250: ID C7 4A 21 ok` |
| [4] firmware demod | `riconosciuto: Palosaari "latest"` |
| [5] front-end | `firmware caricato e verificato (parita' ok)`, `calibrazione completata` |
| scansione | per ogni multiplex: `AGGANCIATO`, CNR, Mbit/s e **i nomi dei canali** letti dalla SDT |
| registrazione | una riga al secondo con Mbit/s, MB ed errori CC; al termine il file `.ts` |

Il file `.ts` si apre con **VLC**: se audio e video funzionano, l'intera catena è verificata (antenna → tuner → demodulatore → USB → PC).

Come leggere i valori:
- **CNR**: rapporto segnale/rumore. In DVB-T 64-QAM servono circa 18–20 dB per una ricezione stabile.
- **segnale %**: valore relativo dell'AGC, **non calibrato**. Serve solo per confronti tra canali.
- **errori CC**: pacchetti mancanti nel flusso. Devono restare a 0, o quasi, durante la registrazione.
- **pacchetti errati**: contatore del demodulatore per l'ultima finestra di misura.

## Associare WinUSB (se non è già stato fatto)
Procedura Microsoft ([WinUSB installation](https://learn.microsoft.com/windows-hardware/drivers/usbcon/winusb-installation)):
1. Apri **Gestione dispositivi**, poi tasto destro su **Xbox USB Tuner** → **Aggiorna driver**.
2. Scegli **Cerca il software del driver nel computer**, poi **Scegli manualmente da un elenco**.
3. Seleziona la classe **Dispositivi USB (Universal Serial Bus)**, poi **WinUsb Device**, e conferma con **Sì**.

**Per tornare indietro**: tasto destro su **WinUsb Device** → **Disinstalla dispositivo**, poi scollega e ricollega il tuner. Non spuntare "elimina il driver".

## Limiti noti di questa versione
- **Mai eseguito sull'hardware prima della tua prova**: la logica è verificata solo con test automatici che simulano i chip.
- Solo DVB-T e DVB-T2 a 8 MHz (DVB-C non è previsto). I valori CNR e "segnale" sono calcolati con le formule del driver Linux.
- Dati misurati in DVB-T2 (modulazione, code rate…) e lettura della lista dei PLP: non ancora implementati.

## Compilazione (sviluppatori)
```bash
make test                        # test unitari del nucleo (Linux, gcc)
make -C tools/xbtprobe package   # xbtprobe.exe (mingw-w64)
```

## Licenza
Il codice di demodulatore e tuner porta in C la logica dei driver Linux `mn88472.c` (Antti Palosaari) e `tda18250.c` (Olli Salonen), entrambi GPL-2.0-or-later. Per questo il progetto è distribuito come **GPL-2.0-only** (decisione provvisoria, vedi `RISKS.md` §3). Il firmware DiB0700 è © 2009 DiBcom e si ridistribuisce secondo `LICENSE.dib0700` (ISC).
