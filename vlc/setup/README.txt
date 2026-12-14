Xbox One TV Tuner per VLC
=========================

Chiavetta: Xbox One Digital TV Tuner (Microsoft, USB 045E:02D5).
Serve VLC 3.0.x a 64 bit.

COME SI GUARDA LA TV
1. Aprire VLC.
2. Media -> Apri dispositivo di acquisizione.
3. Modalita' di acquisizione: "TV - digitale".
4. Scegliere DVB-T, DVB-T2 oppure DVB-C.
5. Scrivere la frequenza in kHz (per esempio 610000).
   - DVB-T/T2: banda 8 MHz (7 MHz per alcuni canali VHF).
   - DVB-C: symbol rate (per esempio 6900000) e modulazione.
     Il DVB-C non e' ancora stato provato su un cavo vero.
6. Premere Riproduci.
7. Il canale si sceglie da Riproduzione -> Programma.

FIRMWARE
Nella cartella <VLC>\plugins\access servono:
- dvb-usb-dib0700-1.20.fw (installato dal setup);
- dvb-demod-mn88472-02.fw (2005 byte, non distribuibile).
  Il setup lo copia se viene indicato; altrimenti va copiato a mano.

DRIVER
Il setup associa alla chiavetta il driver Microsoft WinUSB, come faceva Zadig.
Per farlo crea su questo computer un certificato valido solo per la firma del
codice e lo aggiunge a "Autorita' di certificazione radice attendibili" e
"Autori attendibili". Con quel certificato firma il catalogo del pacchetto,
poi distrugge subito la chiave privata: il certificato non puo' piu' firmare
nient'altro.
Nessun driver kernel non Microsoft viene installato. Secure Boot e la firma
dei driver restano attivi.
La disinstallazione (Impostazioni -> App installate) rimuove plugin,
pacchetto driver e certificato.

Se il driver BDA di prova di questo progetto era installato, il setup lo
sostituisce sulla chiavetta: la chiavetta funziona in VLC e non piu' nei
programmi BDA. Il driver BDA si puo' riassegnare da Gestione dispositivi ->
Aggiorna driver.

PROBLEMI
- Registro del setup: C:\Program Files\Xbox One TV Tuner VLC\setup.log
- Registro di VLC: Strumenti -> Messaggi, dettaglio 2, filtro "xboxtuner".
