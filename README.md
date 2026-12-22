# BeyondATC Toolbar for X-Plane 12

**Release 1.2.0**

BeyondATC Toolbar is an X-Plane 12 plugin that brings key BeyondATC controls and information
into a window inside the simulator. The same interface is available in both 2D and VR.

> The plugin requires the BeyondATC application to be running on the same computer. It does not
> replace the BeyondATC application or the official BeyondATC plugin for X-Plane.

**Developed and tested with X-Plane 12.4.4.**

*Note: This plugin was vibe coded and manually checked. It is provided "as is", without warranty of any kind, and is not affiliated with BeyondATC or Laminar Research.*

## Features

- ATC log and CPDLC messages, with traffic and CPDLC filters.
- Airport- and category-grouped frequencies, with COM1 and COM2 tuning.
- D-ATIS for the currently selected airport, refreshed every 10 seconds while connected and the
  flight is ready.
- Departure and arrival airport selectors: at 50% flight progress, the selection automatically
  switches to the arrival airport only if the departure airport is selected at that time. A
  manually selected arrival airport is not overridden.
- Pilot actions, radio status, callsign, and ATIS indicator.
- Bind **Select BeyondATC response 1** through **Select BeyondATC response 10** to keyboard,
  joystick, or VR controller commands in X-Plane to select the corresponding available pilot
  response. The optional **Show Action Hotkey Numbers** setting displays matching number badges
  on the first ten response buttons.
- Communication status, including Speaking, Awaiting response, Processing, and Queued.
- Auto Respond, Auto Tune Radio, Show Traffic, and Show CPDLC Messages settings.
- Voice Volume and remaining Premium Characters.
- IFR / SimBrief, VFR / SimBrief, and (when available) VFR / SIM flight start from the Home screen.
  VFR / SIM uses the simulator flight plan when available; otherwise it starts without a plan
  from the nearest airport.

Selecting a frequency sends the command to BeyondATC. The plugin does not directly modify the
aircraft's radio DataRefs.

## Requirements

- X-Plane 12 for Windows, 64-bit.
- BeyondATC installed and running on the same computer, with its local WebSocket connection
  available on port `41716`.

Communication takes place on the local computer (`127.0.0.1` or `localhost`); no remote server
configuration is required.

## Installation

1. Download the **BeyondATC Toolbar 1.2.0** archive from
   [Releases](https://github.com/enricolister/beyond_atc_xplane_toolbar/releases).
2. Close X-Plane before installing or updating the plugin.
3. Extract the `BATC_UI` folder from the archive into:

   ```text
   <X-Plane 12 folder>\Resources\plugins\
   ```

   The plugin file should then be located at:

   ```text
   <X-Plane 12 folder>\Resources\plugins\BATC_UI\64\win.xpl
   ```

4. Start X-Plane 12 and BeyondATC.
5. In X-Plane, open **Plugins → BeyondATC Toolbar → Toggle Window**.

To assign a key or button, find **Toggle BeyondATC toolbar window** among the custom commands in
X-Plane's keyboard or joystick settings.
The ten **Select BeyondATC response 1–10** commands can be assigned there as well. In the
toolbar's Settings tab, enable **Show Action Hotkey Numbers** to display the corresponding
number badges; this preference is saved in `Output\preferences\batc_ui.json`.

To update, close X-Plane and replace the `BATC_UI` folder with the one from the new release. To
uninstall, close X-Plane and remove `Resources\plugins\BATC_UI`.

## Usage and troubleshooting

- If **BeyondATC Not Connected** is displayed, make sure BeyondATC is running and its local
  service is available on port `41716`; then reopen the window or wait for the automatic
  reconnection attempt.
- The ATC log, frequencies, and D-ATIS depend on the data received from BeyondATC and may vary
  with flight state and data coverage.
- Frequency changes are sent to BeyondATC; updating the aircraft radio depends on synchronization
  handled by the BeyondATC application and plugin.

## Building from source

The supported build environment is Windows x64 with Visual Studio/MSVC, CMake, and the X-Plane
12 SDK. On the first CMake configure, project dependencies are downloaded, so Internet access is
required.

From **Developer PowerShell for Visual Studio**, or a prompt where CMake and MSVC are available:

```powershell
cmake -S . -B build `
  -DXPSDK_DIR="C:\path\to\xp12-SDK" `
  -DXPLANE_DIR="C:\path\to\X-Plane 12"
cmake --build build --config Release
```

The plugin is generated at `build\BATC_UI\64\win.xpl`. If `XPLANE_DIR` points to a valid X-Plane
installation, the Release target automatically copies the plugin to
`Resources\plugins\BATC_UI\64\win.xpl`. Close X-Plane before building if the simulator may have
the plugin file in use.

### Technology stack

- C++17 and CMake.
- X-Plane Plugin SDK.
- Dear ImGui, integrated through `ImgWindow`, for the 2D/VR window.
- IXWebSocket for the local connection to BeyondATC.
- nlohmann/json for JSON messages.

The WebSocket client runs on a separate thread. X-Plane SDK and Dear ImGui calls are handled on
the simulator's main thread; state updates are exchanged through synchronized queues.

## Protocol and compatibility

The plugin uses BeyondATC's local WebSocket protocol, described in
[`PROTOCOL.md`](PROTOCOL.md). This document was reconstructed from available source code and is
**not an official BeyondATC API specification**. The protocol may change between application
versions.

To report a problem, open a
[GitHub Issue](https://github.com/enricolister/beyond_atc_xplane_toolbar/issues) and include
the plugin, X-Plane, and BeyondATC versions, steps to reproduce, and any relevant logs. Do not
include personal or sensitive information.

## License

The plugin code is distributed under the [MIT License](LICENSE). The repository license does
not grant rights to BeyondATC, its trademarks, or other referenced products. Dependencies
downloaded or included by CMake remain subject to their respective licenses.

---

# BeyondATC Toolbar per X-Plane 12 - (ITALIANO)

**Release 1.2.0**

BeyondATC Toolbar è un plugin per X-Plane 12 che porta i principali controlli e le
informazioni di BeyondATC in una finestra integrata nel simulatore. La stessa interfaccia è
utilizzabile in 2D e in VR.

> Il plugin richiede l'applicazione BeyondATC in esecuzione sullo stesso computer. Non è un
> sostituto dell'applicazione BeyondATC né del plugin BeyondATC ufficiale per X-Plane.

**Sviluppato e testato con X-Plane 12.4.4.**

*Nota: Questo plugin è stato realizzato tramite vibe coding e revisionato manualmente. Viene fornito "così com'è" ("as is"), senza garanzie di alcun tipo, e non è affiliato a BeyondATC o Laminar Research.*

## Funzionalità

- Log ATC e messaggi CPDLC, con filtri per traffico e CPDLC.
- Frequenze organizzate per aeroporto e categoria, con sintonizzazione COM1 e COM2.
- D-ATIS associato all'aeroporto selezionato, aggiornato ogni 10 secondi quando la connessione è
  attiva e il volo è pronto.
- Selettori per aeroporto di partenza e arrivo: al 50% del progresso del volo passa
  automaticamente all'arrivo solo se in quel momento è selezionata la partenza. La selezione
  manuale dell'arrivo non viene sovrascritta.
- Azioni del pilota, stato delle radio, callsign e indicatore ATIS.
- I comandi **Select BeyondATC response 1** fino a **Select BeyondATC response 10** possono essere
  associati a tastiera, joystick o controller VR nelle impostazioni di X-Plane e selezionano la
  risposta pilota corrispondente. L'opzione **Show Action Hotkey Numbers** mostra i badge numerici
  sui primi dieci pulsanti delle risposte.
- Stato delle comunicazioni, inclusi Speaking, Awaiting response, Processing e Queued.
- Impostazioni Auto Respond, Auto Tune Radio, Show Traffic e Show CPDLC Messages.
- Voice Volume e indicazione dei Premium Characters rimanenti.
- Avvio IFR / SimBrief, VFR / SimBrief e, quando disponibile, VFR / SIM dalla schermata Home.
  VFR / SIM usa il piano di volo del simulatore, se disponibile; altrimenti avvia il volo senza
  piano dall'aeroporto più vicino.

La selezione di una frequenza invia il comando a BeyondATC. Il plugin non modifica direttamente
i DataRef radio dell'aeromobile.

## Requisiti

- X-Plane 12 per Windows, 64 bit.
- BeyondATC installato e in esecuzione sullo stesso computer, con la connessione locale
  disponibile sulla porta WebSocket `41716`.

La comunicazione avviene sulla macchina locale (`127.0.0.1` o `localhost`); non è richiesto
configurare un server remoto.

## Installazione

1. Scarica l'archivio **BeyondATC Toolbar 1.2.0** dalla sezione
   [Releases](https://github.com/enricolister/beyond_atc_xplane_toolbar/releases).
2. Chiudi X-Plane prima di installare o aggiornare il plugin.
3. Estrai la cartella `BATC_UI` dall'archivio in:

   ```text
   <Cartella di X-Plane 12>\Resources\plugins\
   ```

   Al termine, il plugin deve trovarsi in:

   ```text
   <Cartella di X-Plane 12>\Resources\plugins\BATC_UI\64\win.xpl
   ```

4. Avvia X-Plane 12 e BeyondATC.
5. In X-Plane apri **Plugins → BeyondATC Toolbar → Toggle Window**.

Per assegnare un tasto o un pulsante, cerca **Toggle BeyondATC toolbar window** tra i comandi
personalizzati nelle impostazioni di tastiera o joystick di X-Plane.
Puoi assegnare allo stesso modo i dieci comandi **Select BeyondATC response 1–10**. Nella scheda
Settings della toolbar, attiva **Show Action Hotkey Numbers** per mostrare i badge corrispondenti;
la preferenza viene salvata in `Output\preferences\batc_ui.json`.

Per aggiornare, chiudi X-Plane e sostituisci la cartella `BATC_UI` con quella della nuova
release. Per rimuovere il plugin, chiudi X-Plane ed elimina
`Resources\plugins\BATC_UI`.

## Utilizzo e risoluzione dei problemi

- Se compare la schermata **BeyondATC Not Connected**, verifica che BeyondATC sia avviato e che
  il servizio locale sia disponibile sulla porta `41716`; poi riapri la finestra o attendi il
  tentativo automatico di riconnessione.
- Log, frequenze e D-ATIS dipendono dai dati ricevuti dall'applicazione BeyondATC e possono
  variare in base allo stato del volo e alla copertura dei dati.
- Il cambio frequenza viene inoltrato a BeyondATC; l'aggiornamento della radio sul velivolo
  dipende dalla sincronizzazione gestita dall'applicazione e dal plugin BeyondATC.

## Build dai sorgenti

La build supportata dal progetto è Windows x64 con Visual Studio/MSVC, CMake e X-Plane 12 SDK.
Al primo configure CMake scarica le dipendenze dichiarate nel progetto, quindi è necessario
l'accesso a Internet.

Da **Developer PowerShell for Visual Studio** o da un prompt in cui CMake e MSVC sono disponibili:

```powershell
cmake -S . -B build `
  -DXPSDK_DIR="C:\path\to\xp12-SDK" `
  -DXPLANE_DIR="C:\path\to\X-Plane 12"
cmake --build build --config Release
```

Il plugin viene generato in `build\BATC_UI\64\win.xpl`. Se `XPLANE_DIR` punta a
un'installazione di X-Plane valida, il target Release copia automaticamente il plugin in
`Resources\plugins\BATC_UI\64\win.xpl`; chiudi X-Plane prima di compilare quando il simulatore
potrebbe tenere il file in uso.

### Stack tecnico

- C++17 e CMake.
- X-Plane Plugin SDK.
- Dear ImGui, integrato tramite `ImgWindow`, per la finestra 2D/VR.
- IXWebSocket per la connessione locale a BeyondATC.
- nlohmann/json per i messaggi JSON.

Il client WebSocket lavora su un thread separato. Le chiamate a X-Plane SDK e Dear ImGui sono
gestite sul main thread del simulatore; gli aggiornamenti di stato passano attraverso code
sincronizzate.

## Protocollo e compatibilità

Il plugin usa il protocollo WebSocket locale di BeyondATC descritto in
[`PROTOCOL.md`](PROTOCOL.md). Questo documento è stato ricostruito dal codice sorgente
disponibile e **non è una specifica ufficiale dell'API BeyondATC**. Il protocollo potrebbe
cambiare tra versioni dell'applicazione.

Per segnalare un problema, apri una
[GitHub Issue](https://github.com/enricolister/beyond_atc_xplane_toolbar/issues) indicando la
versione del plugin, la versione di X-Plane e di BeyondATC, i passaggi per riprodurlo e gli
eventuali log pertinenti. Non includere dati personali o informazioni sensibili.

## Licenza

Il codice del plugin è distribuito con licenza [MIT](LICENSE). La licenza del repository non
concede diritti su BeyondATC, sui suoi marchi o sugli altri prodotti citati. Le dipendenze
incluse o scaricate da CMake restano soggette alle rispettive licenze.
