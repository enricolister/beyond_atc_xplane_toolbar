# BeyondATC Toolbar WebSocket Protocol (reverse-engineered)

> **Disclaimer:** This document is an unofficial, community-reconstructed technical reference created strictly for interoperability purposes. It is **not** an official API specification and is **not affiliated with, endorsed by, or supported by BeyondATC or Laminar Research**. The protocol details described herein are provided **"as is"**, without warranty of any kind, and may change without notice in future versions of BeyondATC. All trademarks and product names belong to their respective owners.

## 1. Scope and evidence

This document records what the toolbar code actually sends, parses, and persists. Its evidence is
limited to:

- `msfs-toolbar-source-new/html_ui/InGamePanels/beyondatc_toolbar/beyondatc_toolbar_pretty.js`
- `msfs-toolbar-source-new/html_ui/InGamePanels/beyondatc_toolbar/beyondatc_toolbar.html`

These are the MSFS 2024 toolbar 3.2.0 references. The 3.1.0 package is retained in
`msfs-toolbar-source/` for historical comparison; version differences are summarized in
`msfs-toolbar-source-new/general-info.md`.

It is a consumer-side protocol description, not an official BeyondATC API specification. The
toolbar receives WebSocket text frames and dispatches them by string prefix. There is no common
JSON envelope, message ID, negotiated protocol version, or formal schema validation in the code.
Some payload shapes below are therefore the fields consumed by the toolbar, not proof that the app
never sends additional fields.

In the examples, `␠` is shown as an ordinary space and angle-bracketed values are placeholders.
Unless a row says “JSON payload”, the frame is plain text. JSON is embedded after the prefix in
the same text frame; it is not a separate WebSocket frame.

## 2. Connection and lifecycle

### Endpoint selection

- WebSocket URL format: `ws://<host>:41716`
- Hosts, in retry order: `127.0.0.1`, then `localhost`, alternating on every call to
  `initializeWebSocket()`.
- Initial `wsHostIndex` is `-1`, so the first attempted URL is
  `ws://127.0.0.1:41716`; the next is `ws://localhost:41716`.
- The host is alternated, not selected based on an independent reachability test.
- The source contains no TLS, authentication, subprotocol, or URL path.

### Open, keep-alive, and close

1. The panel calls `connect()` after initialization; it delegates to
   `initializeWebSocket()`.
2. On socket `open`, the toolbar resets its inbound-message timestamp, marks the UI connected,
   requests `atc_log`, and requests `datis` plus `frequencies` if the frequency tab is active.
3. Every 20 seconds while that socket generation remains current, the toolbar sends exactly this
   raw text frame:

   ```text
   ping
   ```

   This is not JSON and has no newline or colon added by the toolbar. A synchronous send exception
   causes the socket to be closed.
4. An inbound frame beginning with `Pong:` sets `pongCapable = true`. Its suffix is not inspected.
   The code does not correlate a pong with a particular ping.
5. On close, the toolbar clears the connect watchdog and keep-alive timer, schedules a reconnect
   after 2 seconds, calls `probeLoopback()`, and enters the disconnected UI.
6. On socket `error`, it logs the error; the close event is relied on for reconnection.

### Watchdogs and reconnection

- **Connect watchdog:** after creating a socket, an 8-second timer closes it if it is still in
  `CONNECTING` (`readyState === 0`). The close handler then schedules a retry after 2 seconds.
- **Scheduled retry:** `scheduleReconnect(2000)` clears any previous reconnect timer and retries
  after 2 seconds.
- **Supervisor:** a 5-second interval checks the socket. If no socket is connecting or open and
  more than 10 seconds have elapsed since the last attempt, it retries as a secondary recovery
  path.
- **Inbound silence:** while open, if the app has sent at least one `Pong:` and no inbound frame
  of any kind has arrived for more than 60 seconds, the supervisor closes the socket. Any inbound
  frame refreshes the timestamp, not only a pong.
- **No pong ever seen:** the 60-second inbound-silence close is disabled until `Pong:` has been
  observed at least once. The code does not enforce a heartbeat timeout on a connection that has
  never demonstrated pong support.
- Each socket gets a generation number. Event callbacks from older socket generations are ignored.

The method named `probeLoopback()` returns immediately; its HTTP `GET http://<host>:41716/` probe
is unreachable code. Do not treat it as an active connectivity check.

### Startup requests

- On each successful connection: `atc_log`.
- If the frequency tab is selected at connect time: `datis`, then `frequencies`.
- While connected and until a `Settings:` payload has parsed successfully: send `settings` every
  3 seconds. This request loop stops when settings arrive, the socket generation changes, or the
  socket ceases to be open.
- Selecting the frequency tab sends `datis` and `frequencies`.
- When a `LoadState:` transition reaches `ready` while the frequency tab is active, it refreshes
  both; if the app is not ready at the first check, another refresh is scheduled 2 seconds later.
- The filter toggles clear the current ATC log and send `atc_log` again.

These timing rules describe the MSFS 3.2.0 reference. The X-Plane client additionally requests
both `frequencies` and `datis` every 10 seconds while connected and in the `ready` load stage;
the periodic refresh is independent of the selected tab.

## 3. Inbound messages: BeyondATC app -> toolbar

### Message dispatch

`processMessage()` examines the complete text frame using `startsWith()`. The following prefixes
are explicitly handled. A prefix not listed here falls through silently. JSON parse failures are
logged; behavior after a failure varies by message, as noted below.

Although dispatch checks only the prefix, several handlers remove a literal `"<Prefix>: "` (colon
plus one space) before parsing/rendering. For those messages, omitting the space can leave the
prefix in the payload and cause a parse/display error. `AppError:`, `Prompt:`, `Callsign:`,
`Com2:`, and `Progress:` have explicit handling for both spaced and unspaced variants; do not
assume all prefixes share that tolerance.

### ATC and CPDLC log

All of these carry plain text, not JSON. The text after the prefix is rendered as the message
body.

| Frame format | Meaning and handling |
|---|---|
| `ATC: <text>` | ATC/controller message. Rendered with the tower icon. |
| `ATCTraffic: <text>` | ATC message tagged as traffic; hidden when the local traffic filter is enabled. |
| `Player: <text>` | Pilot message. |
| `Traffic: <text>` | Other-aircraft traffic message; hidden when the local traffic filter is enabled. |
| `CPDLC_ATC: <text>` | Controller CPDLC message; hidden when the local CPDLC filter is enabled. |
| `CPDLC_Pilot: <text>` | Pilot CPDLC message; hidden when the local CPDLC filter is enabled. |

The toolbar strips the exact prefix plus a space for display. It does not parse timestamps, speaker
IDs, message IDs, or structured log fields.

### Facility / COM1

```text
Facility: <facility-or-state>|<frequency>
```

The suffix is plain text. The toolbar splits it on `|`:

- segment 0: facility name or radio state;
- segment 1: displayed frequency, trimmed; absent if there is no second segment.

Known hard-coded state labels include `Radio Off`, `Nothing Tuned`, `No Station Tuned`, and
`No BeyondATC Connection`. These labels suppress the live-frequency display. If the `RadioMute`
state says COM1 is muted and a frequency is present, the displayed name becomes `Muted`.

The code does not validate the number of segments or define escaping for a `|` in a facility name
or frequency. On connect it locally renders `No Station Tuned|`; that is not an app message.

### Frequencies

```text
Frequencies: <JSON array>
```

Consumed shape:

```json
[
  {
    "type": "Tower",
    "airport": "KABC",
    "airportName": "Example Airport",
    "frequency": "118.000",
    "cpdlcLogonCode": "optional display string",
    "runways": "09 27",
    "stationType": "optional weather-station code",
    "approachDepartureLabel": "optional ApproachDeparture category label",
    "name": "optional VFR service name"
  }
]
```

Field interpretation:

| Field | Type used by toolbar | Meaning / handling |
|---|---|---|
| `type` | string | `Center` entries go to the center list; `VFR` entries go to the VFR list; `None` entries are ignored after airport grouping; all other values group airport frequencies by type. |
| `airport` | string | Airport identifier; defaults to `""` when falsy. |
| `airportName` | string | Display name; defaults to `""` when falsy. |
| `frequency` | string or value compared exactly | Displayed and sent back on tune; duplicate entries with the same type and frequency are suppressed. |
| `cpdlcLogonCode` | string | Optional badge when non-empty. |
| `runways` | string | Optional whitespace-separated runway labels. |
| `stationType` | string | Used for AWOS label selection: `ASOS` -> `ASOS`, `AWS` -> `AWIS`, `AWI` -> `AWIB`; other/mixed values display `AWOS`. |
| `approachDepartureLabel` | string | In 3.2.0, used as the display label for an `ApproachDeparture` group when truthy; the toolbar reads it from the first frequency in that group. Otherwise the label falls back to `TRACON`. |
| `name` | string | Used as the label for VFR service entries; otherwise the UI uses `VFR Service`. |

No schema validator checks that the top-level value is an array or that individual fields have the
expected type. The parser also performs a literal `,]` -> `]` repair before `JSON.parse()`.
The X-Plane port also reads `approachDepartureLabel` from the first frequency in an
`ApproachDeparture` group, falling back to `TRACON` when it is missing or empty.

### Actions / pilot response options

```text
Actions: [<action 1>¬<action 2>]
```

This is not parsed as JSON. The toolbar removes the first and last character of the suffix, then
splits on the hard-coded character `¬` (U+00AC) if present, otherwise on commas. Items are trimmed
and empty items removed. Each item is displayed as an action button and sent back verbatim in
`set_action: <action>`.

The code assumes a bracketed list but does not validate its delimiters, escaping, or whether a
comma can occur inside an action. This exact wire representation needs runtime confirmation.

### Auto-response and auto-tune options

```text
AutoTune: true
AutoRespond: false
```

The suffix is treated as a boolean only when it is exactly the lowercase string `true`; any other
value renders false. These are server/app states and are distinct from locally persisted filters.

### Radio mute state

```text
RadioMute: {"com1":true,"com2":false}
```

JSON object fields consumed:

| Field | Coercion | Meaning |
|---|---|---|
| `com1` | JavaScript truthiness (`!!value`); missing -> false | Whether COM1 is muted. |
| `com2` | JavaScript truthiness (`!!value`); missing -> false | Whether COM2 is muted. |

When either value changes, the toolbar re-renders the last facility and COM2 payload if available.
The code does not require literal JSON booleans; for example, a non-empty string is truthy.

### Actions visibility and queued communications

| Frame | Behavior |
|---|---|
| `HideActions:<anything>` | Recognized but currently a no-op; suffix is ignored. |
| `QueuedAction:<anything>` | Recognized but currently a no-op; suffix is ignored. |
| `CommsState: {"mode":"queued","text":"<request>"}` | Drives the communications status bar and action visibility. Consumed fields are `mode` and `text`; falsy/missing values default to `"ready"` and `""`. `queued` is a mode value, not a separate `QueuedAction` payload. |

The toolbar treats `ready` and `traffic` as non-busy modes; other mode strings hide the actions
buttons and display status. Recognized modes also include `speaking`, `awaiting`, and `processing`
for status styling, but no closed enum is enforced.

### DATIS

```text
DATIS: <ICAO>|<letter>|<text>
DATIS_END:
```

- Each `DATIS:` frame is split on `|`. Segment 0 is `icao`, segment 1 is `letter`, and all
  remaining segments are rejoined with `|` as `atisText`.
- Empty/missing segments become empty strings.
- `DATIS_END:` commits the accumulated batch, retaining the last non-empty-ICAO entry per ICAO.
- The frequency view uses the stored DATIS `text` for the airport's `ATIS` frequency. The `letter`
  is stored but is not rendered by the current UI.
- No JSON is used, and there is no escaping for `|` in fields.

### CPDLC auxiliary messages

| Frame | Behavior |
|---|---|
| `CPDLCCode:<anything>` | Recognized but ignored by this toolbar parser. |
| `QueuedAction:<anything>` | Recognized but ignored; see communications-state note above. |

No field schema can be recovered from this consumer because it does not inspect the suffix.

### Information chips

```text
InfoBoxes: [{"title":"<title>","info":"<content>"}]
```

The suffix is JSON; an empty/whitespace-only suffix is treated as `[]`. The UI consumes an array
of objects with:

- `title`: converted to string, with a falsy/missing value becoming `""`;
- `info`: converted to string, with a falsy/missing value becoming `""`; `<br>` tags are treated
  as line breaks in the display.

Other fields are ignored. The parser catches invalid JSON and logs an error.

### COM2

```text
Com2: {"label":"<facility-or-state>","frequency":"<frequency>","monitor":true}
```

Consumed JSON fields:

| Field | Type / behavior |
|---|---|
| `label` | Expected non-empty string; missing/empty hides the COM2 row. |
| `frequency` | Optional displayed value; truthiness determines whether the radio is treated as tuned. |
| `monitor` | Truthiness determines whether the monitor/listen icon is shown, unless COM2 is muted. |

An empty payload hides the row. Invalid JSON is logged and also hides the row. `RadioMute.com2`
can replace a live label with `Muted`.

### Settings

```text
Settings: <JSON object>
```

The object is retained as current app settings. The UI reads the following fields; this is the
consumer-side shape, not an exhaustive server schema:

| Field | Expected/used type | Purpose |
|---|---|---|
| `simIs2024` | boolean-like | Taxi-arrow setting visibility; defaults to enabled unless exactly `false`. |
| `taxiArrowsShown` | boolean-like | Taxi arrows toggle. |
| `uiSounds` | boolean-like | UI sound toggle. |
| `trafficOn` | boolean-like | AI traffic toggle. |
| `navigraphLinked` | boolean-like | Prerequisite for live traffic. |
| `navigraphUltimate` | boolean-like | Prerequisite for live traffic. |
| `navigraphLiveTraffic` | boolean-like | Navigraph live traffic toggle. |
| `voiceVolume` | integer-like, UI range 0-100 | Voice volume slider. |
| `parkedDensity` | integer-like, UI range 0-10 | Parked traffic density. |
| `departuresDensity` | integer-like, UI range 0-10 | Departure traffic density. |
| `arrivalsDensity` | integer-like, UI range 0-10 | Arrival traffic density. |
| `enrouteDensity` | integer-like, UI range 0-10 | Enroute traffic density. |
| `voiceQualityOptions` | array of `{ "value": ..., "label": ... }` objects | Options for controller and traffic voices; entries without `value` are skipped. |
| `controllerVoice` | scalar/stringified for comparison | Selected controller voice option. |
| `trafficVoice` | scalar/stringified for comparison | Selected traffic voice option. |
| `dynamicVoiceOn` | boolean-like; optional | Presence controls whether co-pilot voice controls are shown. |
| `voiceGenderOptions` | array of `{ "value": ..., "label": ... }` objects | Options for dynamic voice gender; entries without `value` are skipped. |
| `dynamicVoiceGender` | scalar | Selected dynamic gender; displayed as a string. |
| `autoRespondVoiceOptions` | array of strings | Manual auto-response voice labels, indexed by array position. |
| `autoRespondVoice` | integer-like | Selected manual voice index. |
| `premiumUnitsMax` | integer-like; optional | Presence enables premium balance display. |
| `premiumUnits` | integer-like | Remaining premium units. |

Missing optional fields generally result in hidden controls, empty option lists, or zero-like slider
display. The toolbar does not persist this settings object locally; changes are sent to the app.

### Flight lifecycle, prompts, and errors

| Frame | Payload schema / handling |
|---|---|
| `Wipe:<anything>` | Suffix ignored. Clears current flight UI state and sets local load state to `loading` / `Loading Flight...`. |
| `LoadState: {"stage":"loading","text":"...","pct":25,"vfr":false,"loggedIn":true}` | JSON fields: `stage` string (falsy/missing -> `"ready"`), `text` string (falsy/missing -> `""`), `pct` number (otherwise -> `-1`), `vfr` (coerced to boolean), `loggedIn` (false only when exactly `false`, otherwise true). The UI explicitly recognizes `menu`, `ready`, and `turnaround`; other stages display the loading view. `vfr` gates VFR choices in menu; `loggedIn === false` hides flight choices. |
| `Progress: {"from":"KAAA","to":"KBBB","pct":42}` | JSON object consumed by the frequency page. `from`/`to` select endpoints; `pct` is parsed for progress display and clamped visually to 0-100. Empty suffix clears progress. |
| `AppError: {"fatal":false,"text":"..."}` | JSON fields consumed: `fatal` (truthiness selects Error vs Warning styling) and `text` (displayed). An empty suffix or invalid JSON clears the error. |
| `Prompt: {"id":"<id>","title":"...","text":"...","yesLabel":"...","noLabel":"..."}` | JSON fields consumed: `id` (required to display and answer), `title`, `text`, `yesLabel`, `noLabel`. Missing display fields use `"BeyondATC"`, `""`, `"Yes"`, and `"No"` respectively. Empty/invalid JSON clears the prompt. |
| `Callsign: {"full":"<full>","shortForm":"<short>"}` | JSON fields consumed: `full` (required for display) and optional `shortForm`. Missing/empty payload clears the callsign. |
| `ToolbarVersion:<version>` | Plain text, trimmed; compared with hard-coded toolbar version `3.2` for the update indicator. |
| `Pong:<anything>` | Sets pong capability; payload after colon ignored. |
| `Donut:<anything>` | Suffix ignored; adds one decorative donut element. |

`AppError` is displayed as an Error/Warning overlay according to `fatal`, independently of
`LoadState`; dismissing it sends `ack_error` and clears the local overlay. The underlying screen
continues to follow `LoadState`, so the error frame alone does not force a return to the flight
menu. The X-Plane port also accepts the legacy `Error:` prefix for this payload.

In the X-Plane frequency tab, route progress is stored separately from flight-loading
progress. The departure and arrival airport buttons allow manual selection; when progress
crosses 50%, the selected airport changes from departure to arrival only if departure is
selected at that point. An arrival selection is left unchanged.

The HTML contains a separate local “Quit Flight” confirmation. Confirming it sends
`quit_to_menu`; canceling sends nothing. This dialog is not an inbound `Prompt:` message.

## 4. Outbound messages: toolbar -> BeyondATC app

`sendToApp()` sends its argument verbatim as one WebSocket text frame if and only if the socket is
open. There is no global JSON wrapper. The normal protocol strings below are exact (including
case, underscores, and colon placement).

| Frame sent | Payload and trigger |
|---|---|
| `ping` | Raw keep-alive text every 20 seconds while connected. |
| `atc_log` | Request ATC log on connect and after changing local traffic/CPDLC filters. |
| `datis` | Request DATIS when opening/refreshing the frequency page. |
| `frequencies` | Request frequency list when opening/refreshing the frequency page. |
| `settings` | Request app settings every 3 seconds after connect until a valid `Settings:` payload is received. |
| `set_autotune: true` / `set_autotune: false` | Main “Auto Tune Radio” toggle; lowercase boolean text. |
| `set_autorespond: true` / `set_autorespond: false` | Main “Auto Respond” toggle; lowercase boolean text. |
| `set_frequency: <frequency>` | Select a COM1 frequency from a frequency-list item. |
| `set_frequency_com2: <frequency>` | Select a COM2 frequency from a frequency-list item. |
| `set_action: <action text>` | Select an action from `Actions:`; action text is appended verbatim. |
| `start_flight: IFR` | Start an IFR flight. |
| `start_flight: VFR_SIMBRIEF` | Start VFR using SimBrief. |
| `start_flight: VFR_MSFS` | Start the VFR simulator option. In the 3.2.0 UI it is labeled `SIM`; its tooltip says it uses the simulator flight plan if present, otherwise starts without a plan from the nearest airport. The command token remains `VFR_MSFS`. |
| `prompt_reply:<id>:yes` / `prompt_reply:<id>:no` | Answer the active prompt; no spaces are inserted around either colon. |
| `turnaround` | Start turnaround from the turnaround button. |
| `quit_to_menu` | Confirm return to the BeyondATC main menu from the toolbar's local quit dialog. |
| `ack_error` | Acknowledge/dismiss an app error. |
| `play_sample: autoRespond` | Play auto-response voice sample. |
| `play_sample: controller` | Play controller voice sample. |
| `play_sample: traffic` | Play traffic voice sample. |
| `set_setting: {"key":"<setting>","value":<value>}` | Change one app setting; JSON is generated with `JSON.stringify({key, value})`. `value` keeps its runtime type (boolean, number, or string depending on control). |

Examples of settings keys passed through `set_setting` include `taxiArrowsShown`, `uiSounds`,
`trafficOn`, `navigraphLiveTraffic`, `dynamicVoiceOn`, `dynamicVoiceGender`,
`autoRespondVoice`, `controllerVoice`, `trafficVoice`, `voiceVolume`, `parkedDensity`,
`departuresDensity`, `arrivalsDensity`, and `enrouteDensity`.

The request/control strings are inferred from the toolbar call sites only. Their server-side
semantics, acknowledgement behavior, valid frequencies, and allowed setting values are not
specified in this repository. In particular:

- `VFR_MSFS` is explicitly hard-coded in the HTML/JS. In 3.2.0 the button label and tooltip
  describe a generic simulator VFR option, but the command name remains simulator-specific;
  its server-side behavior is not independently specified here.
- Prompt IDs and action text are concatenated without escaping. IDs/actions containing delimiters
  may be ambiguous.
- `set_frequency*` sends the selected frequency string exactly as received; no frequency
  normalization is performed.

## 5. Local persistence

The only application preferences read/written by this JS are the four keys below. They are stored
as strings:

| Logical key | `localStorage` key | MSFS stored-data key | Stored values | Default |
|---|---|---|---|---|
| Show traffic in log | `batcShowTraffic` | `BATC_batcShowTraffic` | `"1"` = shown, `"0"` = hidden | `"1"` |
| Show CPDLC in log | `batcShowCPDLC` | `BATC_batcShowCPDLC` | `"1"` = shown, `"0"` = hidden | `"1"` |
| Actions panel collapsed | `batcActionsCollapsed` | `BATC_batcActionsCollapsed` | `"1"` = collapsed, `"0"` = expanded | `"0"` |
| Options panel collapsed | `batcOptionsCollapsed` | `BATC_batcOptionsCollapsed` | `"1"` = collapsed, `"0"` = expanded | `"0"` |

`readPref(key, default)` checks `window.localStorage.getItem(key)` first. If the result is anything
other than `null` (including an empty string), it wins. Only if localStorage access fails or returns
`null` does it check `GetStoredData("BATC_" + key)`; a stored-data value of `null` or `""` is
ignored. It then uses the supplied default.

`writePref(key, value)` attempts both `localStorage.setItem(key, value)` and
`SetStoredData("BATC_" + key, String(value))`. Failures are caught and silently ignored. Filter
toggles store the shown/hidden state as `"1"`/`"0"` and request a fresh `atc_log`; the collapse
preferences affect only panel layout.

No other `localStorage`, `GetStoredData`, or `SetStoredData` key is used by this file. App settings
received in `Settings:` live in memory and are sent back via `set_setting`; they are not included
in this local preference store.

## 6. Hard-coded behavior and runtime verification checklist

The following are implementation facts or ambiguities that should be verified against a running
BeyondATC version before implementing a new client:

1. **Port and host behavior:** port `41716` and the two loopback hosts are fixed in the code. Verify
   whether this port/protocol is stable across BeyondATC releases.
2. **Heartbeat contract:** the client sends literal lowercase `ping`; it only recognizes inbound
   frames starting with `Pong:`. Verify the app's exact response and whether it expects any payload.
3. **Dead-peer detection:** a 60-second silence timeout is only enabled after at least one `Pong:`;
   otherwise an open but unresponsive socket can remain considered connected.
4. **Fallback probe:** the HTTP probe is disabled by an unconditional early return, so there is no
   HTTP fallback or active port probe.
5. **Non-JSON legacy formats:** `Facility`, `DATIS`, and `Actions` use delimiters without escaping.
   Verify the exact terminators, whitespace, and how delimiter characters inside values are
   represented.
6. **Frequency payload:** verify actual `type` values, numeric-vs-string representation of
   `frequency`, and optional fields. `stationType` mappings and airport grouping are toolbar-side
   assumptions.
7. **COM2 payload:** `Com2` is parsed as JSON with `label`, `frequency`, and `monitor`, but this
   repository does not define the producer schema or units.
8. **Settings payload:** the UI consumes the listed subset; verify missing/nullable values,
   option object shapes, enum values, and numeric bounds with runtime captures.
9. **Prompt reply format:** `prompt_reply:<id>:yes|no` has no escaping or JSON encoding. Verify ID
   character constraints.
10. **Ignored message types:** `HideActions:`, `CPDLCCode:`, and `QueuedAction:` are recognized but
    do nothing in this toolbar. Do not infer their payload schemas or behavior from the parser.
11. **Error/loading states:** `LoadState`, `AppError`, and `Prompt` use permissive JSON parsing and
    defaults rather than a strict schema; test invalid and partial payloads.
12. **No acknowledgements or request correlation:** requests are sent as bare text commands and the
    consumer code does not correlate responses with requests.
13. **Local filters:** traffic and CPDLC filtering is performed by the toolbar; the app is asked to
    resend `atc_log`, not sent a filter setting.

