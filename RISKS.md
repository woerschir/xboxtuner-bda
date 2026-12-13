# RISKS.md — Rischi, incertezze e licenze

Ogni rischio ha probabilità (P) e impatto (I) su una scala Bassa/Media/Alta, più una mitigazione.

## 1. Rischi tecnici

| # | Rischio | P | I | Dettagli | Mitigazione |
|---|---|---|---|---|---|
| T1 | **Descrittore USB diverso da quanto presunto** (interfacce, alt setting, endpoint) | M | M | Il codice Linux usa EP 0x01/0x82 ma non documenta il descrittore completo | Primo esperimento: dump USBView/`lsusb -v` (ROADMAP fase 0) |
| T2 | **Stato freddo/caldo** e comportamento di `GET_VERSION` a freddo diversi su Windows | M | M | Linux usa "≤0 byte = freddo" | Misurarlo nel banco di prova WinUSB |
| T3 | **Errori I²C silenziosi** (NAK non segnalati dal firmware) | M | A | Bug analogo documentato da [THOR] su un altro bridge; tuning apparentemente riuscito ma senza TS | Rilettura dei registri critici; controllo delle lunghezze; confronto con trace Linux |
| T4 | **DVB-T2 instabile** | A | A | 🔶 Wiki LinuxTV: problemi in Germania; [THOR] corregge PLP e falsi lock | Basarsi su [THOR]; test sul campo con multiplex T2 reali; prima DVB-T |
| T5 | **DVB-T2 in BDA poco documentato** (proprietà PLP, selezione T/T2) | A | A | Nessuna menzione in learn.microsoft.com (`stream/`); `KSPROPERTY_BDA_PLP_NUMBER` assente dagli header mingw | Verificare sul WDK; rilevamento automatico T/T2 nel driver; property set privato |
| T6 | **AVStream + KMDF miniport mode** non documentato | M | M | La documentazione AVStream non cita KMDF | Spike dedicato (fase 2); ripiego su USB WDM puro |
| T7 | **Compatibilità applicazioni** (DVBViewer/ProgDVB/MediaPortal hanno esigenze diverse: topologia, medium, proprietà) | M | A | Comportamenti non documentati delle singole applicazioni | Test incrementali con GraphStudioNext, poi con ogni applicazione; mantenere la topologia classica a 2 filtri |
| T8 | **Throughput / perdita pacchetti** con letture bulk non ottimizzate | M | M | Fino a ~50 Mbit/s (⚠️ teorico); buffer Linux 3948 B (bug non multiplo di 512) | Letture multiple in coda, buffer multipli di 512, contatori di continuità TS |
| T9 | **Power management / selective suspend**: perdita del firmware RAM | M | M | Non gestito esplicitamente in Linux per Xbox | Disabilitare selective suspend inizialmente; ricaricare il firmware al resume |
| T10 | **Variante hardware diversa** (revisioni PCB, tuner A/B, modello USA ATSC) | B-M | M | ID chip variabili (A/B, master/slave) | Il probe accetta solo combinazioni note; il modello ATSC è fuori ambito |
| T11 | **Statistiche non calibrate** (strength relativa) | A | B | Nessuna conversione a dBm nel codice Linux | Documentare come approssimazione |
| T12 | **Tempi di blocco a PASSIVE_LEVEL** (attese IRQ tuner fino a 500 ms × 2, `min_delay` di 1 s) | M | M | Possibili timeout lato applicazione | Thread di lavoro dedicato; misurare i tempi reali |
| T13 | **Bug ereditati dall'upstream** (errori ignorati, shift con segno, ordine di teardown) | A | M | Elencati in LINUX_DRIVER_ANALYSIS.md §3 | Applicare le lezioni di [THOR] fin dal progetto |

## 2. Rischi di processo e piattaforma

| # | Rischio | Dettagli | Mitigazione |
|---|---|---|---|
| P1 | **Firma del driver** | Windows 10/11 x64 richiede driver kernel firmati da Microsoft per la distribuzione (attestation signing tramite Partner Center, che richiede un certificato EV ⚠️ da verificare sui requisiti attuali). Secure Boot impedisce il test-signing. | Sviluppo con `bcdedit /set testsigning on` su **macchina/VM dedicata**; decidere la strategia di distribuzione prima della fase 6 |
| P2 | **Instabilità del sistema** (BSOD) durante lo sviluppo kernel | Inevitabile nelle prime fasi | Macchina di test separata, debug kernel (KDNET), Driver Verifier, snapshot; mai installazioni automatiche |
| P3 | **Disponibilità dell'hardware** | Prodotto fuori produzione (⚠️) | Procurare almeno 2 esemplari |
| P4 | **Strumenti di analisi USB** | Serve uno sniffer (Wireshark+USBPcap su Windows, usbmon su Linux) per confrontare le sequenze | Catturare il traffico Linux di riferimento prima del porting |

## 3. Licenze — analisi (non costituisce consulenza legale)

### 3.1 Licenze del codice di riferimento (✅ verificate nelle intestazioni SPDX)
| File | Licenza |
|---|---|
| `dib0700_core.c`, `dib0700_devices.c`, `dib0700.h` | **GPL-2.0-only** (© DiBcom SA 2005-6, Patrick Boettcher) |
| `dvb-usb-firmware.c`, `usb-urb.c`, framework dvb-usb | GPL-2.0 |
| `mn88472.c` | GPL-2.0-or-later (© 2013 Antti Palosaari) |
| `tda18250.c` | GPL-2.0-or-later (© 2017 Olli Salonen) |
| Modifiche [THOR] | ⚠️ derivate, quindi GPL (verificare eventuali file LICENSE nel repository) |

### 3.2 Implicazioni
1. **Tradurre/portare** il codice C di questi file (anche riscritto riga per riga) produce quasi certamente un'**opera derivata**: il driver Windows dovrebbe essere distribuito sotto **GPL-2.0** (compatibile con tutti i file sopra, visto che `-or-later` include la v2).
2. Un driver Windows GPL-2.0 si collega a `ks.lib`, `ksguid.lib`, `bdasup.lib`, `usbd.lib`, `wdf*.lib`. ⚠️ L'eccezione GPLv2 per i "componenti principali del sistema operativo" (*system library exception*) è generalmente ritenuta applicabile a librerie fornite con il sistema operativo. **Per le librerie statiche del WDK (es. `bdasup.lib`) l'applicabilità è meno chiara**: serve una valutazione legale.
3. Alternativa **clean-room**: un gruppo documenta il comportamento sul bus (sequenze di registri osservate, cioè fatti) e un altro implementa senza leggere il codice GPL. Le sequenze di valori di registro sono in gran parte dati funzionali, ma la loro selezione e organizzazione potrebbe essere protetta: **non dare per scontato** che siano liberamente riutilizzabili.
4. **Raccomandazione**: licenziare il progetto **GPL-2.0-only** (o GPL-2.0-or-later) fin dall'inizio, mantenere gli avvisi di copyright degli autori originali nei moduli `core/`, e far fare una revisione legale prima della prima release binaria. Evita il rischio più grande (relicenziamento) al costo di escludere utilizzi proprietari.
5. Header Panasonic `MN88472.h` citato da [THOR] (mirror SDK HiSilicon): **non usarlo** finché la provenienza e la licenza non sono chiare.

### 3.3 Firmware
| File | Ridistribuibile? |
|---|---|
| `dvb-usb-dib0700-1.20.fw` | ✅ Sì: licenza permissiva DiBcom (stile ISC), con avviso di copyright da mantenere |
| `dvb-demod-mn88472-02.fw` | ❓ **Non chiaro**: nessuna licenza esplicita; proviene da pacchetti driver di terze parti. **Non includerlo nel repository né nei pacchetti** finché non si ottiene un permesso; fornire istruzioni/script di estrazione |

### 3.4 Marchi
"Xbox" e "Microsoft" sono marchi registrati. Il progetto deve chiarire di essere **non ufficiale** e non affiliato. Evitare loghi e usare il nome del prodotto solo in modo descrittivo.

## 4. Informazioni mancanti (riepilogo)
1. Descrittore USB completo del dispositivo.
2. Datasheet DiB0700, MN88472, TDA18250 (nessuno pubblico verificato).
3. Versione firmware effettiva riportata dal bridge.
4. Segnalazione degli errori I²C da parte del firmware del bridge.
5. Definizione ufficiale della proprietà PLP nel WDK.
6. Requisiti BDA specifici di DVBViewer/ProgDVB/MediaPortal per DVB-T2.
7. Esistenza di un driver Windows ufficiale per 045E:02D5: 🔶 fonti di forum dicono che Microsoft **non** ha mai rilasciato driver Windows per questo modello, e Hauppauge offre driver per il proprio prodotto "Digital TV Tuner for Xbox One". ❓ Non è verificato se il driver Hauppauge riconosca 045E:02D5. **Verificarlo prima di investire nello sviluppo kernel (ROADMAP fase 0).**
