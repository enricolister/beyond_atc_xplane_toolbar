# BeyondATC Toolbar - analisi e procedura di porting verso X-Plane 12

## Obiettivo

Questo repository contiene il pacchetto Microsoft Flight Simulator 2024 per la toolbar BeyondATC.
L'obiettivo del porting non è convertire il pacchetto MSFS in luogo di X-Plane: va ricostruita la
parte di integrazione con X-Plane e adattata o riscritta l'interfaccia.

La funzione principale è:

- collegarsi a BeyondATC tramite WebSocket locale;
- mostrare log ATC, frequenze, azioni e stato del volo;
- inviare comandi, richieste, impostazioni e selezioni radio a BeyondATC;
- rendere disponibili gli stessi controlli in 2D e in VR tramite un'unica finestra Dear ImGui.

Il nome della cartella resta legato al progetto originale; il contenuto attuale non è un plugin
X-Plane.

## Stato attuale del repository

- `msfs-toolbar-source/manifest.json`: pacchetto MSFS/Microsoft Flight Simulator 2024.
- `msfs-toolbar-source/layout.json`: indice dei file del pacchetto, con percorsi, dimensioni e date.
- `msfs-toolbar-source/html_ui/InGamePanels/beyondatc_toolbar/beyondatc_toolbar.html`: struttura
  dell'interfaccia e registrazione dei componenti personalizzati MSFS.
- `msfs-toolbar-source/html_ui/InGamePanels/beyondatc_toolbar/beyondatc_toolbar.js`: logica
  applicativa, connessione WebSocket, gestione dello stato, comandi e rendering dinamico.
- `msfs-toolbar-source/html_ui/InGamePanels/beyondatc_toolbar/beyondatc_toolbar_pretty.js`: stesso file
  beyondatc_toolbar.js, ma elaborato da Prettier per una lettura più facile.
- `msfs-toolbar-source/html_ui/InGamePanels/beyondatc_toolbar/beyondatc_toolbar.css`: stile
  dell'interfaccia. Una parte del CSS dipende dalle variabili e dai template visivi di MSFS.
- `msfs-toolbar-source/html_ui/icons/toolbar/*.svg`: icone testuali SVG.
- `msfs-toolbar-source/ContentInfo/beyondatc_toolbar/Thumbnail.jpg`: immagine del pacchetto MSFS.
- `msfs-toolbar-source/InGamePanels/beyondatc-toolbar.spb`: registro/pannello compilato MSFS binario.
- `LICENSè: licenza MIT del repository.
- .gitignore: ignora `msfs-toolbar-source/`.

Il lavoro sorgente principale è ignorato da Git. Prima di iniziare lo sviluppo bisogna decidere
quali nuovi file X-Plane devono essere tracciati e modificare `.gitignorè di conseguenza. Non
eliminare o sostituire il sorgente MSFS finchè non esiste almeno una versione X-Plane verificata.

## Architettura da portare

Il punto di riutilizzo migliore è separare subito tre livelli:

1. **Protocollo BeyondATC**: mantenere la comunicazione WebSocket verso `127.0.0.1:41716`,
   i tentativi di riconnessione, il ping keep-alive, i messaggi in ingresso e i comandi in uscita.
2. **Modello e stato**: mantenere separatamente stato connessione, frequenze, messaggi ATC,
   azioni, facility radio, impostazioni e preferenze locali.
3. **Interfaccia**: sostituire i componenti HTML MSFS con un sistema X-Plane. La scelta finale
   dipende da usabilità 2D/VR e dal comportamento della BeyondATC API.

Il codice attuale usa direttamente API browser e custom element MSFS:

- `Coherent.call` e `RegisterViewListener`;
- `ingame-ui`, `tab-menu`, `virtual-scroll` e altri template importati;
- `GetStoredDatà/`SetStoredDatà;
- `window.localStoragè;
- `WebSocket`;
- classi e variabili CSS dei template MSFS.

Queste parti non sono trasferibili direttamente. Nel nuovo progetto, i comandi simulatore radio,
tasti, configurazioni persistenti e finestre devono essere implementati con le API X-Plane.

### Stack scelto

Lo stack del plugin X-Plane è:

- **C++17** e **CMake** per il plugin e la build;
- **Dear ImGui**, integrato tramite **`ImgWindow`**, per l'interfaccia;
- **IXWebSocket** per il collegamento al WebSocket locale di BeyondATC;
- **nlohmann/json** per serializzare e interpretare i messaggi JSON.

La stessa finestra ImGui è utilizzata sia in 2D che in VR: con `XPLMDisplay` o il wrapper
`ImgWindow` si cambia la modalità di posizionamento (ad esempio `xplm_WindowVR`), senza creare
un secondo livello UI. Markup, gerarchia e stile MSFS restano un riferimento funzionale/visivo;
la UI viene ricostruita in ImGui.

Il plugin prepara una singola `ImgFontAtlas` condivisa prima di creare la finestra: prova a
caricare `Resources/fonts/Roboto-Regular.ttf` dalla directory X-Plane a 16.5 px, quindi usa
Segoe UI di Windows e infine il font predefinito ImGui. L'atlas condiviso evita di duplicare i
dati del font al disable/enable del plugin; `ImgWindow` lo associa al contesto ImGui e crea la
texture dell'atlas prima del rendering.

### Threading e accesso alle API

Il client IXWebSocket deve operare su un thread di rete separato (`std::thread`), cosi` le
operazioni di rete e le callback non bloccano il main thread di X-Plane. Le callback di rete non
devono mai chiamare `XPLM*` o `ImGui::*`: queste API vanno usate esclusivamente sul main thread.

La rete e l'interfaccia si scambiano messaggi/dati tramite code protette da `std::mutex`. Il
FlightLoop o il DrawCallback consuma gli aggiornamenti di rete sul main thread e li applica allo
stato/UI; le azioni generate dalla UI vengono accodate e inviate dal thread di rete. Proteggere
anche arresto e riavvio del thread, svuotamento delle code e sincronizzazione durante
`XPluginDisablè/`XPluginStop`.

## Procedura consigliata

### Fase 0 - inventario e baseline

1. Conservare una copia del pacchetto MSFS originale.
2. Eseguire il repository su Git con `.gitignorè corretto e tracciare:
   `READMè, sorgenti, manifest/metadata X-Plane, script di build e test.
3. Installare X-Plane 12, MSFS non è necessario per la build X-Plane ma puo` restare utile solo come
   riferimento.
4. Installare BeyondATC e verificare l'avvio su X-Plane 12.
5. Verificare manualmente che `127.0.0.1:41716` sia raggiungibile e che il WebSocket risponda.
   Il sorgente attuale contiene già questo endpoint e un intervallo keep-alive di 20 secondi.

### Fase 1 - estrarre il protocollo BATC

1. Rendere leggibile una copia temporanea del JS con Prettier o un beautifier equivalente.
   Il file originale è valido ma quasi completamente in una sola riga.
2. Individuare 'processMessage', `sendToApp`, i nomi dei messaggi WebSocket e tutti i payload.
3. Catalogare ingressi e comandi in una tabella: nome, payload atteso, effetto, frequenza e errori.
4. Creare un client di protocollo indipendente dalla UI.
5. Implementare riconnessione, watchdog, timeout, ping/pong e stato disconnesso.
6. Conservare una sessione di test che registra solo messaggi locali non sensibili.
7. Nel plugin, inoltrare gli aggiornamenti e i comandi alle code thread-safe; le callback WebSocket
   non devono invocare API XPLM o ImGui.

Non procedere ad associare direttamente comandi radio finchè il protocollo BeyondATC non è
documentato o osservato in un ambiente controllato. L'integrazione attuale contiene alcuni
comportamenti hard-coded che devono essere verificati contro la versione effettiva dell'app.

### Fase 2 - creare un plugin minimale

1. Scaricare X-Plane SDK nella versione supportata da X-Plane 12.
2. Compilare un plugin che esporta `XPluginStart`, `XPluginStop`, `XPluginEnablè e
   `XPluginDisablè.
3. Creare un menu o un hotkey che apra una finestra.
4. Collegare il client BATC al ciclo runtime del plugin.
5. Visualizzare almeno: connesso/disconnesso, messaggio corrente e facility corrente.
6. Testare installazione in `X-Plane 12/Resources/plugins/<NomePlugin>/64/win.xpl` e ricarica
   plugin.

### Fase 3 - portare la vista

Priorità consigliata:

1. stati iniziali connesso/disconnesso;
2. menu IFR/VFR;
3. log ATC;
4. frequenze e selezione radio;
5. actions/queued request;
6. facility, COM1/COM2 e callsign;
7. settings e prefissi locali;
8. loading, errori e conferma uscita dal flight.

Portare prima il modello dati e i test, poi costruire il rendering. Evitare di copiare il CSS MSFS
perchè dipende da `--screenHeight`, dai template MSFS e da componenti assenti. La gerarchia HTML
puo` essere riutilizzata come checklist, ma non come markup runtime.

### Fase 4 - X-Plane radio e hotkey

In X-Plane 12 è già attivo il plugin ufficiale BeyondATC, che legge dall'aereo i DataRef COM1/COM2
e sincronizza lo stato con l'app desktop. Per evitare due componenti che competono per controllare
la radio:

1. **Priorità**: inviare i comandi di cambio frequenza tramite il protocollo WebSocket BeyondATC,
   quando il protocollo espone il comando corrispondente; lasciare al plugin ufficiale BATC (o al
   simulatore) la sincronizzazione dello stato.
2. Leggere i DataRef X-Plane necessari per visualizzare lo stato corrente; non replicare la logica
   di sincronizzazione già svolta dal plugin ufficiale.
3. Non scrivere direttamente su DataRef radio senza testare la combinazione con il plugin ufficiale
   e gli aerei supportati. In particolare, verificare che una scrittura su
   `sim/cockpit2/radios/actuators/com1_frequency_hz_833` non produca loop, sovrascritture o
   conflitti con aerei di terze parti (ad esempio ToLiss, Zibo e FlightFactor).
4. Usare scritture dirette ai DataRef soltanto se il comportamento è stato verificato per ogni
   integrazione target e se il protocollo WebSocket non offre un comando adeguato.

Per hotkey, menu, dati aircraft e altre funzioni specifiche del simulatore, usare le API XPLM.
Mantenere ogni chiamata XPLM sul main thread.

### Fase 5 - VR e rifinitura

1. Creare una finestra ImGui funzionante tramite `ImgWindow`.
2. Usare la modalità di posizionamento VR (`xplm_WindowVR`) per mostrare la stessa identica
   finestra in VR; non implementare una UI separata.
3. Verificare resize, distanza, leggibilità, interazione clic/touch e ridimensionamento in 2D e VR.
4. Verificare le dimensioni minime attuali: pannello 360x360 nel sorgente MSFS.
5. Testare il pannello con schermi 1080p, 4K e un HMD.
6. Limitare o ridimensionare le liste virtualizzate per evitare frame drops.

### Fase 6 - validazione

Testare almeno:

- BeyondATC non avviato;
- app avviata dopo il plugin;
- perdita temporanea della connessione;
- riconnessione senza duplicare timer/listener;
- chiusura e riapertura del pannello;
- cambio tab e filtraggio;
- tunnel e indirizzo IPv4/localhost;
- radio COM1/COM2;
- frequenza non valida o assente;
- IFR/VFR;
- sessioni lunghe;
- crash o freeze di BeyondATC;
- campi di messaggio vuoti o payload sconosciuti;
- aggiornamento del plugin senza perdita delle preferenze.

## Strumenti da installare

### Necessari

1. **Git/Git LFS**: gestire sorgente e binari.
   Stato locale verificato: Git e Git LFS sono disponibili su Windows.
2. **Visual Studio 2022** con workload "Desktop development with C++", MSVC, Windows SDK e CMake:
   compilazione plugin Windows.
3. **CMake** e Ninja: build ripetibile; CMake non risulta disponibile nel PATH in questo momento.
4. **X-Plane 12**: ambiente runtime e test.
5. **X-Plane SDK**: API ufficiali per plugin, window, menu, hotkey e VR.
   Riferimento ufficiale: <https://developer.x-plane.com/sdk/>
6. **BeyondATC**: applicazione server WebSocket da testare.
7. **Python 3**: utilità di build, parsing, test e formattazione.
   Stato locale verificato: Python 3 risulta disponibile tramite Windows Apps.
8. **Node.js e npm**: opzionali ma utili per Prettier, lint, test browser e generazione asset.
   Stato locale verificato: Node.js/npm non sono disponibili nel PATH in questo momento.
9. **Prettier o js-beautify**: solo per analizzare/formattare una copia del JS minificato.
10. **Dear ImGui** e **ImgWindow**: libreria UI e wrapper ImGui/XPLM usati per disegnare e
    posizionare la stessa finestra sia in 2D sia in VR; acquisirli e integrarli secondo i rispettivi
    repository e le istruzioni del wrapper.
11. **IXWebSocket** e **nlohmann/json**: dipendenze C++ per WebSocket e JSON, gestite tramite
    CMake (ad esempio come dipendenze di progetto o submodule, secondo la configurazione scelta).

### Alternative non selezionate

- **Asio/Boost**: alternative a IXWebSocket, da non aggiungere senza un requisito specifico.
- **OpenSSL**: solo se una libreria o la modalità di rete lo richiede.
- **CEF/Qt/WebView**: solo se si decide di mantenere HTML/CSS/JS.
- **XPPython3**: alternativa non prevista per lo stack C++ scelto.
- **Inno Setup/Wix/NSIS**: eventuale pacchetto installer, non necessario durante lo sviluppo.

Non installare MSFS SDK o strumenti SPB per il runtime X-Plane. Possono servire solo come riferimento
per conservare o confrontare la versione originale MSFS.

### Note tecniche di build (Windows)

Quando si crea da zero `CMakeLists.txt` per il plugin X-Plane:

- definire le macro del preprocessore richieste dagli header SDK:
  `IBM=1`, `XPLM200=1`, `XPLM210=1`, `XPLM300=1`, `XPLM301=1`, `XPLM400=1`;
- configurare il target per produrre una DLL senza prefisso `lib` e con nome esatto `win.xpl`;
- copiare l'output in `X-Plane 12/Resources/plugins/<NomePlugin>/64/win.xpl`.

## Riferimenti del Progetto e Percorsi Locali

- **Specifica del Protocollo (Fase 1 completata):** Fare riferimento esclusivamente a `PROTOCOL.md` nella root del repository per tutti i formati dei messaggi WebSocket (`ws://127.0.0.1:41716`), comandi radio, azioni pilota e chiavi di persistenza. Non rianalizzare la cartella `msfs-toolbar-source/`.
- **X-Plane 12 SDK:** Estratto localmente in `xp12-SDK/` (escluso da Git).
  - Header C/C++: `xp12-SDK/CHeaders/XPLM/` e `xp12-SDK/CHeaders/Widgets/`
  - Librerie Windows x64: `xp12-SDK/Libraries/Win/XPLM_64.lib` e `XPWidgets_64.lib`

## Vincoli Architetturali e Stack Tecnologico (X-Plane 12)

### Stack Scelto (Non negoziabile)

- **Linguaggio e Build:** C++17 con **CMake** (target compiler: MSVC su Windows x64).
- **UI Framework:** **Dear ImGui** integrato tramite **ImgWindow** (basato su `XPLMDisplay`). Un'unica finestra gestisce sia la modalità 2D desktop sia la modalità VR (tramite `xplm_WindowVR`), senza livelli UI separati.
- **Networking & JSON:** **IXWebSocket** (client WebSocket) + **nlohmann/json** (header-only).
- **File `.spb` MSFS:** Da ignorare completamente; su X-Plane 12 l'apertura/chiusura della finestra avviene tramite `XPLMCreateMenu` e un comando custom registrato con `XPLMRegisterCommandHandler`.

### Regole di Thread-Safety (Critico)

- L'SDK di X-Plane (`XPLM*`) e `ImGui` **non sono thread-safe** e devono essere chiamati esclusivamente dal main thread del simulatore.
- `IXWebSocket` deve girare sul proprio thread in background e gestire il ping keep-alive (ogni 20 secondi) senza bloccare il FlightLoop di X-Plane.
- Le callback di rete ('onMessage', 'onOpen', 'onClose') **non devono mai** chiamare funzioni `XPLM*` o `ImGui::*`. Devono serializzare/deserializzare i messaggi JSON e depositarli in una coda protetta da `std::mutex`, che verrà letta e svuotata nel callback grafico/flightloop sul main thread.

### Gestione Frequenze Radio e Coesistenza

- Su X-Plane 12 è già presente il plugin ufficiale di BeyondATC per traffico e telemetria.
- Per evitare conflitti o loop con aerei terze parti (es. ToLiss, Zibo, FlightFactor), il cambio frequenza cliccato nella UI deve prioritariamente inviare l'apposito comando JSON al server WebSocket di BeyondATC (`ws://127.0.0.1:41716`), lasciando che sia l'app/plugin principale a sincronizzare i DataRef radio (`sim/cockpit2/radios/actuators/com1_frequency_hz_833`) ove necessario.

### Ciclo di Vita del Plugin e Pulizia Risorse (`XPluginDisable` / `XPluginStop`)

- **Arresto pulito dei thread di rete:** In `XPluginDisable` e `XPluginStop` è obbligatorio chiudere la connessione `IXWebSocket` (`stop()`) e attendere la terminazione di tutti i thread secondari (`join()`) prima che la funzione ritorni.
- **Distruzione UI:** L'istanza della finestra `ImgWindow` (e il relativo contesto ImGui) deve essere distrutta esplicitamente sul main thread in `XPluginDisable` / `XPluginStop`.
- **Motivazione:** Evita deadlock o crash alla chiusura di X-Plane 12 e impedisce a Windows di mantenere bloccato il file `win.xpl` su disco durante il ricaricamento rapido dei plugin (`sim/operation/reload_plugins` o DataRefTool).

### Requisiti CMake e Compilazione Windows

- Il target CMake deve produrre una libreria dinamica senza prefisso (`PREFIX ""`) con estensione `.xpl` chiamata esattamente **`win.xpl`**.
- Output di destinazione: `<CartellaBuild>/BATC_UI/64/win.xpl`.
- Macro preprocessore obbligatorie: `IBM=1`, `XPLM200=1`, `XPLM210=1`, `XPLM300=1`, `XPLM301=1`, `XPLM400=1`.
- Linkare contro `XPLM_64.lib` e `XPWidgets_64.lib` presenti nell'SDK di X-Plane 12.

## File decifrabili in autonomia

### Sicuri e leggibili

- `.html`: leggibile integralmente, ma contiene markup e import specifici di MSFS.
- `.css`: leggibile integralmente. Gran parte è CSS standard, ma dipende da template MSFS e da
  variabili di schermata quali `--screenHeight`.
- `.js`: leggibile come testo ma la maggior parte è minificata su una sola riga.
  Puo` essere analizzato/formattato con Prettier o js-beautify. La semantica è ricostruibile:
  WebSocket, stato UI, comandi, rendering, preferenze e messaggi sono presenti nel file.
- `.json`: `manifest.json` e `layout.json` sono JSON leggibili.
- `.svg`: SVG XML leggibili e riutilizzabili soltanto se rispettano la licenza e i vincoli del progetto.
- `.md`, `.gitignorè, licenza: testo leggibile.
- `.jpg`: codifica JPEG riconoscibile come immagine, riutilizzabile come asset se necessario.

### Solo parzialmente decifrabili

- `.js` offuscato/minificato: è possibile comprenderne il comportamento, ma nomi brevi, sentinelle
  e sezioni hard-coded rendono meno affidabile una traduzione automatica.
- Protocollo WebSocket BeyondATC: i nomi e una parte dei payload sono presenti nel JS, ma le
  specifiche complete non sono incluse nel repository.
- Componenti HTML MSFS: il DOM è leggibile, ma `ingame-ui`, `tab-menu`, `virtual-scroll` e altri
  elementi richiedono librerie/template esterne assenti dal repository.
- API radio MSFS: alcune integrazioni sono rappresentabili nel codice, ma non esiste un SDK MSFS
  locale nè la relativa documentazione nel repository.

### Richiedono decodifica esterna o asset originali

- Librerie/coherent/runtime del simulatore: richiedono MSFS SDK/toolchain o un framework X-Plane.
- Template `ingame-ui`, `tab-menu`, `virtual-scroll`: assenti dal repository e richiedono i template
  ufficiali MSFS o una nuova implementazione X-Plane.
- Protocollo BeyondATC completo: richiedere documentazione BeyondATC o strumenti ufficiali;
  altrimenti è necessaria reverse engineering controllata osservando le sessioni locali.
- Modelli 3D, animazioni o pannelli VR non presenti: non sono ricostruibili dall'attuale repository.

## Note tecniche rilevate

- Il file MSFS `beyondatc-toolbar.spb` puo` essere ignorato: registra la presenza del pannello/icona
  nella toolbar MSFS e non contiene logica applicativa. In X-Plane menu e comandi del plugin
  sostituiscono tale registrazione tramite API come `XPLMCreateMenu` e
  `XPLMRegisterCommandHandler`; non è necessaria alcuna decodifica dello .spb.
- Il pacchetto dichiara creator BeyondATC, titolo "BeyondATC Toolbar", package version `3.1.0`,
  Microsoft Flight Simulator 2024 e minimale compatibility/build indicati in `manifest.json`.
- Il pannello JavaScript dichiara invece la versione toolbar `"3.1"`.
- Il JS apre WebSocket verso `127.0.0.1:41716` o `localhost:41716`, con fallbacks e riconnessione.
- La UI usa 'window.localStorage' e `GetStoredData("BATC_<chiave>")` come preferenze persistenti.
- Il pannello supporta log ATC, frequenze/DATIS, COM2, chip informativi, azioni, turnaround,
  settings e conferme.
- Il CSS usa custom properties MSFS e unità basate su `--screenHeight`; sono largamente
  incompatibili con X-Plane.
- Il plugin ufficiale BeyondATC per X-Plane 12 sincronizza già i DataRef radio dell'aereo con
  l'app. Il nuovo pannello deve privilegiare i comandi WebSocket BATC e non competere con quella
  sincronizzazione.
- Le callback di rete non devono chiamare XPLM o ImGui; usare code thread-safe e consumarle dal
  FlightLoop/DrawCallback sul main thread.
- Su Windows, il plugin deve essere prodotto come `64/win.xpl` senza prefisso `lib` e compilato
  con le macro SDK elencate nella sezione di build.
- Il repository contiene `LICENSè MIT per il codice di Enrico Lister. Prima del riuso verificare
  separatamente licenze o diritti su codice BeyondATC, asset grafici, nomi e branding.
- Il sorgente MSFS è ignorato da `.gitignorè, quindi non attualmente tracciato nel repository.
- Il codice contiene una breve stringa Base64 in una Easter egg grafica: non è un formato dato
  principale e non deve essere portata se non documentata dal progetto.

## Criteri di accettazione del porting

Il porting puo` essere considerato completo quando:

1. il plugin si carica in X-Plane 12 su Windows senza alterare i file del gioco;
2. il pannello si apre da menu/hotkey e resta in VR;
3. la connessione BeyondATC si stabilisce e si recupera dopo una disconnessione;
4. log, frequenze, COM1/COM2, azioni e settings hanno il comportamento previsto;
5. le preferenze sopravvivono a riavvio plugin e simulatore;
6. il caricamento e la lista messaggi non degradano il frame rate;
7. il progetto include build documentata, pacchetto plugin distribuibile e test riproducibili;
8. i file proprietari MSFS/SPB non vengono presentati come plugin X-Plane portabile;
9. la licenza e i diritti degli asset sono verificati prima della pubblicazione.
