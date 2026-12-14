# Piano: prima beta pubblica con firma ufficiale

Stato al 14/12/2026: driver 0.3.2 provato su VM Windows (test-signing) con AltDVB.
Sintonia DVB-T/DVB-T2, aggancio e streaming funzionano. Da chiarire: crash di
AltDVB in riproduzione osservato con la 0.3.1.

## 1. Fatti verificati sulla firma (documentazione Microsoft, learn.microsoft.com)

Fonti: `dashboard/driver-signing-offerings.md` (03/2026),
`dashboard/code-signing-attestation.md` (07/2025),
`dashboard/hardware-program-register.md` (08/2026),
`dashboard/code-signing-reqs.md` (repo MicrosoftDocs/windows-driver-docs).

- Con Secure Boot attivo, Windows 10/11 carica solo driver kernel firmati da
  Microsoft tramite Partner Center (Hardware Dev Center). Un certificato
  proprio non basta (vale solo in test-signing).
- Due strade:
  - **Firma ad attestazione**: senza test HLK. Microsoft la descrive come
    "for testing purposes only". Funziona su Windows 10 Desktop e successivi
    (non su Windows Server). Non è pubblicabile su Windows Update per gli
    utenti normali, e il driver risulta "non Windows Certified".
  - **WHCP / HLK**: test con Hardware Lab Kit e invio dei log. Funziona anche
    su Server e permette la pubblicazione su Windows Update.
- Entrambe richiedono:
  - la registrazione al Windows Hardware Developer Program come
    **organizzazione**, cioè un account Microsoft Entra ID con amministratore
    globale, un referente legale e i dati aziendali (D-U-N-S facoltativo);
  - un **certificato EV di firma del codice**, valido al momento dell'invio.
- Il pacchetto da inviare è un CAB con, in una sottocartella, .inf, .sys e
  .cat (il .cat viene rigenerato da Microsoft). Il CAB va firmato con il
  certificato EV.
- Il CAB dovrebbe contenere anche il .pdb, che Microsoft usa per l'analisi
  automatica dei crash.

## 2. Bloccanti e punti aperti

| # | Punto | Tipo |
|---|-------|------|
| B1 | Serve un soggetto giuridico che possa avere un certificato EV e un account Partner Center. Se una ditta individuale basti dipende dalla CA: da verificare. Costo annuale del certificato EV. | bloccante organizzativo |
| B2 | Il .pdb: gcc/mingw produce DWARF, non PDB. Strade possibili: clang + lld in modalità MinGW con CodeView, oppure verificare se il dashboard accetta l'invio senza .pdb. | tecnico, da verificare |
| B3 | Hardware ID `USB\VID_045E&PID_02D5` appartiene a Microsoft. Non so se il dashboard accetti una firma per un HWID di un altro produttore. | da verificare con Microsoft |
| B4 | Marchi: il nome del progetto e il FriendlyName contengono "Xbox". Partner Center fa accettare il Microsoft Marks License Agreement. Valutare un nome neutro (per esempio "Open BDA driver per 045E:02D5"). | legale, da valutare |
| B5 | Firmware MN88472 non ridistribuibile: l'installer non lo può contenere e deve chiederlo all'utente. | vincolo noto |
| B6 | Licenza GPL-2.0 del driver: va bene con la firma Microsoft, ma i sorgenti vanno pubblicati insieme al binario. | vincolo noto |

## 3. Requisiti tecnici del driver prima dell'invio

- [x] Memoria NX (`NonPagedPoolNx`): requisito HVCI / Integrità della memoria.
      Le sezioni del PE sono già senza scrittura+esecuzione e allineate a 4 KB.
- [ ] Test con Integrità della memoria (HVCI) attiva.
- [ ] Driver Verifier (impostazioni standard) durante sintonia, streaming,
      scollegamento a caldo, sospensione e ibernazione.
- [ ] Streaming lungo (almeno 4 ore) senza perdite: contatori "scartati" e
      "fuori sincronismo" a regime vicini a zero.
- [ ] Prove con DVBViewer, ProgDVB, MediaPortal e AltDVB; analisi del crash in
      riproduzione.
- [ ] Statistiche di segnale (intensità e qualità) mostrate correttamente
      dalle applicazioni.
- [ ] Log su file limitato in dimensione o attivabile da registro (oggi cresce
      senza limite).
- [ ] Risorsa di versione (VERSIONINFO) nel .sys.
- [ ] Proprietà PLP (id 12 non verificato) confermata oppure rimossa.

## 4. Installer (indipendente dalla firma)

Proposta: Inno Setup, open source; l'eseguibile si firma con lo stesso
certificato per evitare l'avviso di SmartScreen.

Installazione:
1. Controlli: Windows 10/11 x64, amministratore.
2. Firmware: l'utente sceglie il file `dvb-demod-mn88472-02.fw`. L'installer
   verifica lo SHA-256 contro le versioni note e lo copia in
   `System32\drivers`.
3. `pnputil /add-driver xboxtuner.inf /install`, con il pacchetto firmato da
   Microsoft. Il firmware DiB0700 è ridistribuibile e viene copiato dall'INF.
4. Verifica finale: dispositivo presente e avviato, oppure istruzioni per
   collegarlo.

Disinstallazione:
- trovare l'`oemNN.inf` con `pnputil /enum-drivers`, eseguire
  `pnputil /delete-driver oemNN.inf /uninstall`;
- chiedere se rimuovere anche il firmware.

L'installer non attiva mai il test-signing e non tocca Secure Boot
(regola 10).

## 5. Alternativa se B1 non è percorribile

Il server SAT>IP in modalità utente (opzione B) usa WinUSB, un driver
Microsoft già firmato. Basta un catalogo per l'INF, firmato con un certificato
locale come fa libwdi/Zadig. Non serve né EV né Partner Center, ma le
applicazioni devono supportare SAT>IP invece di BDA (DVBViewer sì; le altre
da verificare).
