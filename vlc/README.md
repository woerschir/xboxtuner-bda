# Plugin VLC — Xbox One Digital TV Tuner (045E:02D5) senza BDA — v0.3.0 sperimentale

Modulo di accesso per **VLC 3.0.x per Windows a 64 bit**. Usa la chiavetta
tramite **WinUSB** (driver Microsoft già firmato), con la stessa logica del
banco di prova xbtprobe (Fase 1) e del driver kernel. Non usa BDA e non
richiede test-signing.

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

1. **Driver USB: WinUSB.** Si usa **Zadig**, come in Fase 1:
   - Options → List All Devices;
   - scegliere il dispositivo 045E:02D5;
   - driver WinUSB → "Replace Driver".

   Se il driver BDA di questo progetto era installato, Zadig lo sostituisce
   sul dispositivo. Per tornare al BDA: Gestione dispositivi → Aggiorna
   driver.
2. **Plugin.** Da PowerShell come amministratore, nella cartella del
   pacchetto:

   ```powershell
   Set-ExecutionPolicy -Scope Process Bypass -Force
   .\install.ps1 -DemodFirmware C:\percorso\dvb-demod-mn88472-02.fw
   ```

   Lo script trova VLC dal registro, controlla che sia a 64 bit e copia in
   `<VLC>\plugins\access`:
   - il plugin;
   - il firmware DiB0700 (incluso);
   - il firmware MN88472, che non è incluso: lo script verifica lo SHA-256
     prima di copiarlo.
3. Riavviare VLC. Non serve rigenerare la cache dei plugin: VLC 3.0 carica i
   plugin nuovi anche se non sono nella cache (`src/modules/bank.c`,
   `AllocatePluginFile`).

Rimozione: `.\install.ps1 -Uninstall`.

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
make -C vlc package    # bin/xboxtuner-vlc-0.3.0.zip
```

`libvlccore.def` elenca i soli simboli di libvlccore usati dal plugin, tutti
presenti in `src/libvlccore.sym` del ramo 3.0.x. La libreria di importazione
viene generata con dlltool.
