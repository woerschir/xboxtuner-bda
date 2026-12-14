# Plugin VLC — Xbox One Digital TV Tuner (045E:02D5) senza BDA — v0.4.1 sperimentale

Modulo di accesso per **VLC 3.0.x per Windows a 64 bit**. Usa la chiavetta
tramite **WinUSB** (driver Microsoft già firmato), con la stessa logica del
banco di prova xbtprobe (Fase 1) e del driver kernel. Non usa BDA e non
richiede test-signing. Dalla 0.4.0 si installa con un unico `Setup.exe`, che
associa da solo WinUSB alla chiavetta: Zadig non serve più.

Questa è una versione sperimentale. DVB-T e DVB-T2 sono provati in VLC
sull'hardware reale; **il DVB-C (novità della 0.3.0) compila e supera i test
sul simulatore, ma non è mai stato provato su un cavo vero**.

## Come si integra in VLC

Si usa la finestra standard **Media → Apri dispositivo di acquisizione →
Modalità di acquisizione "TV - digitale"**:

1. scegliere **DVB-T**, **DVB-T2** oppure **DVB-C**;
2. scrivere la frequenza in kHz (per esempio 610000); per DVB-T/T2 la banda
   (8 MHz), per DVB-C il **symbol rate** (per esempio 6900000 o 6875000) e la
   **modulazione** (QAM automatica oppure 16–256QAM, tipicamente 64 o 256);
3. premere **Riproduci**;
4. il canale del multiplex si sceglie da **Riproduzione → Programma**.

Come funziona l'aggancio (verificato sui sorgenti di VLC 3.0.x):

- La finestra genera un indirizzo del tipo
  `dvb-t://frequency=610000000:bandwidth=8`, in
  `modules/gui/qt/components/open_panels.cpp`, `CaptureOpenPanel::updateMRL`.
- VLC prova i moduli che gestiscono `dvb-t` in ordine di punteggio:
  `src/input/access.c` e `src/modules/bank.c`.
- Questo plugin ha punteggio 10, il modulo BDA integrato "dtv" ha 0, quindi
  viene provato per primo.
- Se la chiavetta non è collegata, o non usa WinUSB, il plugin si fa da parte
  e VLC usa BDA come prima.

Se la frequenza non aggancia con il sistema scelto, il plugin prova anche
l'altro (DVB-T ↔ DVB-T2). Il DVB-C non viene mai provato in automatico: si
usa solo scegliendolo nella finestra (`dvb-c://`). Si può forzare dalle preferenze avanzate di VLC
(Ingresso/Codec → Moduli di accesso → Xbox One TV Tuner) oppure con
l'opzione `:xbt-system=dvb-t2` (oppure `dvb-t`, `dvb-c`).

Indirizzi accettati anche a mano (Media → Apri flusso di rete):

```
dvb-t://frequency=610000000:bandwidth=8
dvb-t2://frequency=626000000:bandwidth=8:plp-id=0
dvb-c://frequency=346000000:modulation=256QAM:srate=6900000
xbt://610
```

## Installazione

Eseguire `xboxtuner-vlc-setup-<versione>.exe` e seguire le pagine. Il setup è
in italiano e in inglese: la lingua si sceglie all'avvio, e quella proposta è
la lingua di Windows. Anche i messaggi del plugin dentro VLC sono in italiano
se Windows è in italiano, altrimenti in inglese.

1. Il setup trova VLC 3.0 a 64 bit dal registro (chiave
   `HKLM\Software\VideoLAN\VLC`). Se VLC manca, propone la pagina di
   download.
2. Cerca il firmware del demodulatore `dvb-demod-mn88472-02.fw` (non
   distribuibile) **nella stessa cartella del setup**. Basta estrarre lo zip e
   copiarci il file. Se non lo trova lì, usa quello già installato in VLC
   oppure lo si sceglie con "Sfoglia…". Il file viene controllato (dimensione
   e SHA-256) prima di copiarlo. Si può anche saltare e copiarlo dopo.
3. Copia in `<VLC>\plugins\access`:
   - il plugin;
   - il firmware DiB0700 (incluso, licenza ISC).
4. Associa il driver **Microsoft WinUSB** alla chiavetta (vedi sotto).
5. Registra la disinstallazione in Impostazioni → App installate.

Non serve rigenerare la cache dei plugin: VLC 3.0 carica i plugin nuovi anche
se non sono nella cache (`src/modules/bank.c`, `AllocatePluginFile`).

Windows può mostrare l'avviso SmartScreen ("Windows ha protetto il PC"),
perché il setup non è firmato con un certificato commerciale: Ulteriori
informazioni → Esegui comunque.

### Perché un driver serve comunque, e cosa installa il setup

Windows non lascia parlare un programma con un dispositivo USB che non ha un
driver. Il driver giusto c'è già in Windows: WinUSB, firmato da Microsoft.
Manca solo l'INF che lo associ a `USB\VID_045E&PID_02D5`.

Windows lo farebbe da solo se la chiavetta avesse i descrittori Microsoft OS.
Non è stato verificato, ma è improbabile: i descrittori vengono dalla ROM del
DiB0700, non da noi.

Windows accetta un INF solo se il suo catalogo è firmato da un certificato
fidato. Il setup (`setup/xbt-setup.c`) fa la stessa cosa che fanno Zadig e
libwdi (`pki.c`: `CreateCat`, `SelfSignFile`, `DeletePrivateKey`). Il codice è
riscritto sulle API documentate di Windows, senza copiare il codice LGPL:

1. genera l'INF secondo il modello Microsoft "Writing a custom INF for WinUSB
   installation" (`Include/Needs = winusb.inf / WINUSB.NT`), con DriverVer
   uguale alla data di oggi;
2. crea il catalogo con l'hash dell'INF;
3. crea un certificato **su questo computer**, valido solo per la firma del
   codice e non utilizzabile come CA;
4. aggiunge il certificato a "Autorità radice" e "Autori attendibili" del
   computer locale;
5. firma il catalogo e **distrugge subito la chiave privata**;
6. installa il pacchetto (`SetupCopyOEMInf`,
   `UpdateDriverForPlugAndPlayDevices`).

Nessun file kernel non Microsoft viene installato: Secure Boot e il controllo
delle firme dei driver restano attivi. La disinstallazione rimuove plugin,
pacchetto driver, nodo del dispositivo e certificato. Registro delle
operazioni: `C:\Program Files\Xbox One TV Tuner VLC\setup.log`.

⚠️ Il setup non è stato ancora eseguito su Windows: la sequenza è quella,
collaudata, di libwdi/Zadig, ma il codice è nuovo.

Se il driver BDA di prova del progetto era installato, il setup lo sostituisce
sulla chiavetta (come faceva Zadig). Per tornare al BDA: Gestione dispositivi
→ Aggiorna driver.

## Diagnostica

Strumenti → Messaggi, livello di dettaglio 2 (debug), filtro "xboxtuner".
Lì compaiono:
- l'avvio del dispositivo e il caricamento dei firmware;
- la sintonia e il tempo di aggancio.

Intensità e qualità del segnale sono fornite a VLC con `STREAM_GET_SIGNAL`.

## Flusso dei dati (0.2.0)

- Un thread dedicato, a priorità alta, tiene sempre 32 letture USB da 56 KB
  in coda. Sono circa 1,8 MB, cioè oltre mezzo secondo a 30 Mbit/s.
- I dati passano a VLC attraverso una coda fino a 32 MB.
- La cache minima vale 1000 ms, anche se "live-caching" è più bassa.
- Alla chiusura il log riporta:
  - i byte ricevuti;
  - i byte scartati perché la coda era piena;
  - la dimensione massima raggiunta dalla coda.

  Se "scartati" è maggiore di 0, è VLC che non legge abbastanza in fretta (CPU
  o decoder), non l'USB.

## DVB-C (0.3.0, non provato)

La logica è ripresa dal codice Linux, senza comandi inventati:

- demodulatore MN88472: `mn88472_set_frontend` / `mn88472_read_status` del
  ramo usato come riferimento per tutto il resto (thor2002ro), con:
  - sistema 0x04 e tabelle a 8 MHz;
  - ricerca QAM sul banco 1, registro 0x00;
  - aggancio da 0x85/0x89/0x84;
  - C/N dai registri 0xA1–0xA4;
- tuner TDA18250: tabelle DVBC_6/DVBC_8 e AGC di `tda18250_set_params` /
  `tda18250_set_agc` (Linux upstream);
- frequenza intermedia DVB-C 4950 kHz da `xbox_one_attach`
  (`dib0700_devices.c`).

Il symbol rate non viene programmato nel demodulatore (lo rileva da solo, come
in Linux). Serve solo a scegliere il filtro del tuner: banda = symbol rate ×
1,15, come in dvb-core per l'Annex A. Gamma accettata: 1–7,2 Msym/s; senza
symbol rate si usa il filtro da 8 MHz.

Cose da verificare sul campo:

- se aggancia;
- se 3 s di attesa bastano;
- se i valori di C/N sono sensati;
- l'Annex B/C (USA/Giappone) non è gestito, come in Linux per questo
  demodulatore.

Se qualcuno lo prova, il log di VLC (Strumenti → Messaggi, dettaglio 2) dice
se il blocco si ferma al tuner, al demodulatore o all'aggancio.

## Limiti noti

- Solo VLC 3.0.x a 64 bit: VLC 4 ha un'interfaccia dei plugin diversa.
- Solo un programma alla volta può usare la chiavetta.
- Cambiare frequenza richiede di riaprire il dispositivo (circa 1–2 s,
  firmware del demodulatore compreso). Cambiare canale nello stesso multiplex
  è immediato.
- Il plugin è GPL-2.0-only. È compatibile con VLC (GPL-2.0-or-later) come
  plugin distribuito a parte.

## Compilazione (Linux, mingw-w64)

```
make -C vlc            # scarica gli header VLC 3.0.x e crea bin/libxboxtuner_plugin.dll
make -C vlc setup      # bin/xboxtuner-vlc-setup-0.4.1.exe (serve NSIS 3: apt install nsis)
```

`libvlccore.def` elenca i soli simboli di libvlccore usati dal plugin, tutti
presenti in `src/libvlccore.sym` del ramo 3.0.x. La libreria di importazione
viene generata con dlltool.
