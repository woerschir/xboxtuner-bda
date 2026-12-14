# ADR-0001 — Driver kernel BDA: AVStream + WDM/URB, compilato con mingw-w64

Stato: **accettata** (dicembre 2026). Contesto: dopo la milestone M1 (Fase 1), l'utente ha scelto l'opzione A, cioè un driver kernel BDA. L'alternativa B (server SAT>IP in user mode) resta il ripiego se A produce troppi errori.

## Decisione

1. **Architettura**: minidriver AVStream (`ks.sys`) con libreria BDA (`bdasup.sys`) e due filtri:
   - tuner (`KSCATEGORY_BDA_NETWORK_TUNER`, nodi RF + COFDM);
   - capture (`KSCATEGORY_BDA_RECEIVER_COMPONENT`, pin TS).
   I due filtri sono collegati tramite medium. Struttura presa dalla documentazione Microsoft (CC-BY 4.0: "Starting a BDA Minidriver", "Mapping Connection Topology", "Configuring a BDA Filter", "Changing BDA Filter Properties", "Connecting Between Pins of Filters for BDA Minidrivers").
2. **USB senza KMDF**: URB WDM (`IOCTL_INTERNAL_USB_SUBMIT_URB`) inviati a `KSDEVICE.NextDeviceObject`. IRP allocati con `IoAllocateIrp` e completamento che restituisce `STATUS_MORE_PROCESSING_REQUIRED`, così non dipendono dagli APC del thread chiamante.
3. **Toolchain**: mingw-w64 su Linux. Gli header ks/ksmedia/bdamedia/bdasup/usb ci sono. L'import lib di `bdasup.sys` viene generata con `dlltool` da `bdasup.def`. Il checksum PE è calcolato con `pe_checksum.py`. Il WDK serve solo sulla macchina di test per la firma (Inf2Cat, signtool).
4. **Nucleo condiviso**: `core/` (C99, nessuna API di sistema) è lo stesso codice verificato su hardware con xbtprobe. Il calcolo del CNR ora usa solo interi (nessuna `libm` nel kernel); errore massimo 1 mdB rispetto a `log10`.

## Motivazioni

- KMDF non è disponibile in mingw-w64. WDM con URB è sufficiente per tre operazioni: control vendor, bulk OUT sincrono, lettore bulk IN continuo.
- Riusare `core/` evita di riscrivere la logica dei chip, che è già validata sul dispositivo.
- La build su Linux è riproducibile in CI senza licenze Visual Studio/WDK.

## Conseguenze e rischi

- ⚠️ Gli header mingw-w64 non sono quelli del WDK. Mancavano alcuni GUID BDA (nodi, categorie, `PINNAME_BDA_TRANSPORT`): sono definiti in `driver/guids.c`, con valori incrociati su due fonti. `KSPROPERTY_BDA_PLP_NUMBER` ❓ resta non verificato: il driver gestisce l'id 12 in via sperimentale.
- ⚠️ Nessuna verifica statica WDK (SDV/CodeQL) né Driver Verifier finché non si prova su Windows. Va eseguito Driver Verifier sulla VM di test (milestone M2).
- Il comportamento di `bdasup.sys` è documentato solo a livello di API. L'implementazione di ReactOS è stata letta solo per capire la semantica, senza copiarne codice.
- La distribuzione pubblica richiede la firma di attestazione Microsoft con certificato EV (RISKS.md P1). Il test-signing serve solo per lo sviluppo.
- Un solo tuner alla volta: il medium ha Id fisso 0. Con due tuner Xbox collegati i grafi potrebbero collegare il capture sbagliato. Da rivedere se serve.

## Scelte di comportamento (non dettate dalla documentazione)

- **DVB-T/T2 automatico**: alla `COMMIT_CHANGES` il thread di lavoro prova prima il sistema già visto su quella frequenza, altrimenti DVB-T (2,5 s) e poi DVB-T2 (4 s). Ricorda l'esito per 64 frequenze.
- **Forza del segnale**: percentuale 0–100 calcolata dall'AGC, non mdB. Non avendo una calibrazione, un valore in mdB sarebbe inventato.
- **Qualità**: euristica dal CNR (10 dB → 20 %, 30 dB → 100 %), ridotta dal PER, minimo 20 % quando agganciato.
- **Commit ripetuti** con gli stessi parametri non risintonizzano, per non interrompere lo stream.
