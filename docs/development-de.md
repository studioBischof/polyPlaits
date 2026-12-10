# polyPlaits

VST3-Instrument auf Basis von Mutable Instruments **Plaits** mit
Surge-**K35**-Filter. Windows x64, JUCE 8, MSVC 2026. **Version 0.6**.

## Status

- [x] Projektgerüst: CMake + JUCE 8.0.15, VST3
- [x] Plaits-DSP (48 kHz / 24-Sample-Blöcke) eingebunden
- [x] 16 Plaits-Modelle (Classic VA bis Hi-Hat) mit Harmonics/Timbre/Morph
- [x] 1-24 Stimmen (Default 12), Unison 1-8 mit Detune 0-100 Cent,
      Amp-ADSR, Pan Spread, Master Volume
- [x] Lineares Resampling 48 kHz → Hostrate
- [x] Filtertypen: LP K35 (Sättigung No/Mild/Moderate/Heavy/Extreme),
      LP Vintage Ladder (Type 1–3, je mit Bass-Compensation),
      LP OB-Xd 12 dB (Standard/Pushed), LP OB-Xd 24 dB
      (6/12/18/24 dB, 24 dB Legacy), LP Diode Ladder (6/12/18/24 dB),
      HP K35 (Sättigung wie LP K35), HP OB-Xd 12 dB,
      BP OB-Xd 12 dB und N OB-Xd 12 dB (je Standard/Pushed)
- [x] Drive-Regler vor dem Filter (0–100, bis +18 dB, wie Pre-Gain im Surge-VCF)
- [x] Filter-Cutoff/Resonanz/Keytrack, Filter-EG, Velocity → Cutoff
- [x] Custom GUI: 5 Spalten, horizontale Slider, ADSR vertikal,
      Model-Dropdown als einspaltige Liste (Name links, Beschreibung rechts),
      Timbre-/Harmonics-/Morph-Subtext, Sättigungs-Dropdown unten in der Filter-Spalte;
      Modell-Auswahl zusätzlich per < / >-Buttons
- [x] Zweistufige Auswahl (Filter Mode, Osc Phase, Steal Mode,
      LFO Mode, LFO Sync) als einzeilige Toggle-Switches
- [x] Alle GUI-Texte skalieren mit der Fenstergröße
- [x] Zwei LFOs (LFO1/LFO2, per Titel-Switch umschaltbar): Sinus, Sägezahn
      auf/ab, Puls, Dreieck, Random, Rate bis 50 Hz, Delay, Fade-in/out,
      Amount auf Cutoff und Amp, Poly/Mono, Sync und freilaufender Free-Modus
- [x] Noise-Regler: Mitte 0, links Pink Noise (-50), rechts White Noise (+50), fein um 0,
      folgt Amp- und Filter-ADSR (Attack/Decay/Sustain/Release)
- [x] Tuning: globales Preset-Tuning -2..+2 Oktaven, Anzeige in
      Halbtönen (-24..+24), Default 0
- [x] Fine Tuning: ±100 Cent (Default 0) zum Feinstimmen
      gegen andere Instrumente
- [x] Latch/Kill unter den OSC-Reglern: gehaltene Noten werden gespeichert,
      ein neuer Akkord nach vollständigem Loslassen ersetzt sie; Kill leert den Speicher
- [x] Modmatrix: 5 Slots; Sources AT, ENV A/F, LFO, LFO2, MODW, RAND,
      SEQ, SEQ T, VEL; Ziele u. a. Amp, Cutoff, Detune, Harmonics,
      LFO/LFO2, Morph, Notes, Pitch, Timbre, Trigger; alphabetisch sortiert
- [x] Step-Sequencer mit SeqT-Notenmodus und optionalem DAW-Sync
      (Transport + BPM-Rate)
- [x] Amp-ADSR (A/D/S/R) zusätzlich zum Filter-ADSR
- [x] Envelope Mode: Digital/Analog jeweils Fast/Slow mit Surge-Envelope-Kurven
- [x] Wählbares Voice-Stealing (Current oder Retrigger); im Retrigger-Modus
      blendet die alte Stimme in ca. 10 ms aus, die neue Note startet mit
      frisch gerendertem Oszillator und 3 ms Fade-in bei 0;
      Velocity- und Cutoff-Glättung; Hüllkurvenparameter werden nur bei
      Änderung neu gesetzt (korrekte Release-Zeiten)
- [x] Velocity → Amp Amount (-100…+100 %, Default +100 %): 0 % = aus,
      negativ = invertiert; 100 % = volle Velocity-Abhängigkeit
- [x] Oscillator-Phase Retrigger/Free: „Free“ lässt die Phase beim
      Anschlagen weiterlaufen statt sie zurückzusetzen (gilt für die
      zustandsbehafteten Plaits-Engines entsprechend)
- [x] Sustain-Pedal (CC64): Noten werden beim Pedal gehalten und erst
      beim Loslassen freigegeben
- [x] Drei Themes per Klick auf den polyPlaits-Schriftzug oder den
      Untertitel oben links:
      Dark (grün), Light (Atari-ST-Schwarzweiß) und Inverse
      (schwarz/weiß, komplett ohne Farbe); die Auswahl wird im
      Plugin-State bzw. DAW-Preset gespeichert
- [x] Size-Button in der Titelzeile: füllt das verfügbare Display;
e      erneuter Klick stellt die vorherige Fenstergröße wieder her
- [x] Filtermodus Poly/Paraphonic: ein gemeinsames Filter für alle Noten
- [x] Master Volume oben rechts in der Titelzeile
- [x] Bipolare Regler (EG Amount, Velocity, Keytrack, LFO Amount,
      LFO > Amp, Mod-Matrix): Mittelmarkierung und Doppelklick = 0
- [x] Pegelanzeige ganz rechts neben dem Master-Slider (immer grün,
      grüner Querbalken hält Übersteuerung kurz fest)
- [x] Beschriftungstexte linksbündig; ADSR-Buchstaben mittig über den Reglern,
      ADSR-Werte 0-100 (Reglerposition), ADSR-Zeiten logarithmisch
      3,9 ms - 32 s wie im Surge-Original
- [x] Preset-System in der Titelzeile: Datei-Dropdown + Save/Save As;
      Rescan und Open Folder liegen im Settings-Overlay unter FOLDER
      (neues Preset mit Namensabfrage, Überschreiben mit Nachfrage)
- [x] Undo/Redo-Pfeile links in der Titelzeile für Parameteränderungen
- [x] Scope: klanggetriggert, Pre/Post-Filter als PRE/POST-Toggle;
      Klick irgendwo ins Scope toggelt, Trigger mit hoher Hysterese für stabile
      Bilder auch bei komplexen Plaits-Wellenformen; vor der ersten Note läuft
      eine zufällige, kursive Begrüßung (HELLO, HALLO, HOLA, CIAO, OLÁ, HEJ,
      BONJOUR, SALUT, AHOJ, HEI, CZEŚĆ, MERHABA) von rechts nach links durchs
      Scope
- [ ] Installer

## Build

```powershell
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 18 2026" -A x64
& $cmake --build build --config Release --target MacroSix_VST3 MacroSixRender --parallel 8
```

Der fertige VST3-Bundle liegt unter `build/MacroSix_artefacts/Release/VST3/polyPlaits.vst3`.
Für den gemeinsamen Ordner nach `../VST3` kopieren.


`vendor/eurorack` ist ein Sparse-Checkout. Falls `vendor/eurorack/plaits`
fehlt:

```powershell
git -C vendor/eurorack sparse-checkout add plaits
```

In `vendor/eurorack/plaits/resources.cc` ist die (ungenutzte) leere Tabelle
`lookup_table_i32_table` um einen `nullptr`-Eintrag ergänzt, weil MSVC
Arrays der Länge 0 ablehnt.

## Artefakte

Die kompilierten VST3-Plugins liegen im gemeinsamen Ordner `../VST3`.

- `../VST3/polyPlaits.vst3` - aktueller Build
- `docs/editor.png` - GUI-Vorschau Dark (1220×696)
- `docs/editor-atari.png` — GUI-Vorschau Light
- `docs/editor-inverse.png` — GUI-Vorschau Inverse
- `docs/editor-large.png` — GUI-Vorschau (1400×800, skaliert)
- `docs/polyplaits_render.wav` — C4, 2 s, Offline-Referenz
- `build/MacroSixRender_artefacts/Release/MacroSixRender.exe` — rendert
  `polyplaits_render.wav` für Offline-Tests

## Presets

Presets liegen als XML-Dateien in:

```
%USERPROFILE%\Documents\polyPlaits\Presets
```

> Hinweis: Der Ordner ist neu (polyPlaits). Presets aus der alten
> polyBraids-Version werden nicht automatisch übernommen; sie können bei
> Bedarf manuell dorthin kopiert werden. Alte Presets laden weiterhin, die
> neuen Parameter Harmonics/Morph starten dann mit ihren Defaults.

- Beim Start wird `Init.xml` automatisch geladen und im Dropdown als
  **„Init“** ausgewählt, solange kein Host-State geladen wurde.
- Dropdown in der Titelzeile lädt ein Preset per Klick.
- Die Pfeile `<` / `>` rechts neben dem Dropdown springen in der
  alphabetischen Preset-Liste vor und zurück (mit Umlauf).
- Preset-Wechsel blenden die Ausgabe kurz aus und wieder ein
  (ca. 10 ms Fade), damit keine Knackser entstehen.
- Das zuletzt geladene Preset wird im Host-State gespeichert und beim
  erneuten Öffnen des Plugins wieder im Dropdown angezeigt.
- Das Theme wird **nicht** in Preset-XMLs gespeichert, sondern nur im
  Plugin- bzw. DAW-State; Preset-Wechsel lassen das Theme unverändert.
- **Rescan** (Settings-Overlay, Abschnitt FOLDER) liest den Preset-Ordner neu
  ein (z. B. nach externem Kopieren); **Open Folder** öffnet ihn im
  Datei-Browser des Systems.
- **Undo/Redo** (Pfeile links) machen Parameteränderungen rückgängig bzw.
  wieder rückgängig; ein Preset-Laden setzt die Undo-Historie zurück.
- **Save** schreibt bei ausgewähltem Preset nach Nachfrage darüber,
  sonst erscheint ein Dialog für einen neuen Namen.
- **Save As** legt immer ein neues Preset an (Namensdialog, Enter speichert).
- Dateinamen werden bereinigt; vorhandene Namen erfordern eine
  Überschreib-Bestätigung.

## Parameter (aktuell)

- Model (0–15, Plaits-Engine) mit Beschreibung; Harmonics/Timbre/Morph mit
  Subtext passend zum gewählten Modell
  - Classic VA, Waveshaping, 2-Op FM, Formant, Harmonic, Wavetable, Chords,
    Speech, Swarm, Noise, Particle, String, Modal, Bass Drum, Snare, Hi-Hat
- Harmonics, Timbre, Morph: 0–100 % (Default je 50 %), Modulationsziele
  der Mod-Matrix
- Cutoff, Resonance, Velocity, Pan Spread und LFO Fade werden auf einer
  0-100-Skala angezeigt (Keytrack: -100…+100 %, Cutoff mit 2 Nachkommastellen)
- LFO Rate: 0.010-50.000 Hz, Anzeige in Hz
- Sequencer Rate: 0.100-50.000 Hz, Anzeige in Hz
- Filtertyp: LP K35, LP Vintage Ladder, LP/HP/BP OB-Xd 12 dB oder LP OB-Xd 24 dB
- Drive (0-100): Pre-Filter-Gain bis +18 dB (wie "Drive" im Surge-VCF)
- K35-Sättigung: No / Mild / Moderate / Heavy / Extreme (Default Moderate)
- Vintage-Ladder-Compensation: Type 1-3 Compensated zuerst,
  dann Type 1-3 ohne Compensation
- OB-Xd 12 dB: Standard / Pushed; OB-Xd 24 dB: 6/12/18/24 dB, 24 dB Legacy
  HP/BP OB-Xd-Cutoff: 20 Hz-2 kHz über den vollen Reglerweg, Mitte ca. 500 Hz
- Keytrack (-100…+100 %, Default +100 %, negativ = invertiert),
  Filter EG Amount (-100…+100 %, Default +50 %)
- Velocity → Cutoff (-100…+100 %, Default +27 %), bipolar
- Filter Attack/Decay/Sustain/Release (Default 4 / 428 / 307 / 204 ms)
- Amp Attack/Decay/Sustain/Release (Default 180 / 76 / 268 / 746 ms)
  A/D/R: 3,9 ms-32 s logarithmisch wie Surge; Anzeige 0-100 = Reglerposition
  (Mitte = 50). Hüllkurvenkurven sind derzeit linear.
- LFO1/LFO2: Shape (Sine/Saw up/Saw down/Pulse/Triangle/Random),
  Mode (Poly/Mono), Sync Free/Synced; im Sync-Modus zeigt der Rate-Slider
  die Division 128/1 bis 1/128 (langsam → schnell, Default 1/4) statt Hz.
  Free-Button: globaler, freilaufender LFO ohne Reset durch Notes, Sequencer
  oder DAW; Synced ist dabei deaktiviert und ausgegraut. Rate 0.010-50.000 Hz,
  Fade-in 0-7,5 s (Default 0.5), Fade-out 0-7,5 s (Default 0),
  Amount auf Cutoff (-100…+100 %, Default 0), Amount auf Amp
  (−100…+100 %, Default 0)
- Noise (Default 0, -50..+50, fein um 0): links Pink, rechts White,
  durchläuft Filter und Amp-ADSR
- Tuning (Default 0, -2..+2 Oktaven = -24..+24 Halbtöne)
- Fine Tuning (Default 0, -100..+100 Cent)
- Latch (Default aus): hält gespielte Noten; Kill löscht den Latch-Speicher;
  "Kill Latch" ist als Automation-Parameter verfügbar (steigende Flanke)
- Modmatrix: 5 × Source (None/AT/ENV A/ENV F/LFO/LFO2/MODW/RAND/SEQ/
  SEQ T/VEL), Destination (None/Amp/Cutoff/Detune/ENV A/ENV F/Fine/
  Harmonics/LFO/LFO2/Morph/Noise/Notes/Pan/Pitch/Range/Rate/Resonance/
  Timbre/Time/Trigger), Amount −100…+100 %, Mittelstellung bei 0 markiert;
  die Auswahllisten werden alphabetisch sortiert
- SEQ T: löst nur bei den Zielen Notes oder Pitch eigene Noten aus; die
  Step-Werte steuern die Pitch-Offsets (±24 Halbtöne bei Amount 100 %), die
  zuletzt gespielte Taste ist der Root (ohne Taste C4). Auf anderen Zielen
  wirkt SEQ T nur als Modulationsquelle, bei None passiert nichts
- Sequencer Sync: der Sync-Button startet und stoppt den Sequencer mit der
  DAW-Timeline (Transport-Start setzt ihn auf Step 1 zurück) und synct die
  Rate an das Host-BPM; der Rate-Regler wird dann zur Division
  128/1…1/128 (langsam → schnell)
- Trigger: löst bei steigender Modulationsflanke einen Oszillator-Retrigger aus
- Scope: Pre/Post-Filter als PRE/POST-Toggle (Default Pre), aktiver Teil grün;
  Klick irgendwo ins Scope toggelt
- Voices 1-24 (Default 12), Unison 1-8 (Default 1, auf Voices begrenzt),
  Detune 0-100 Cent (Default 0, als Spanne über den Unison-Stack);
  jede Note belegt so viele Stimmen, wie Unison angibt, der Pegel wird mit
  1/√Unison kompensiert
- Steal Mode: Current oder Retrigger (Default Retrigger)
- Osc Phase: Retrigger (Phase bei Note-On zurücksetzen) oder Free (weiterlaufen)
- Velocity → Amp (-100…+100 %, Default +100 %): 0 % = aus,
  negativ = invertiert; 100 % = volle Velocity-Abhängigkeit
- Filter Mode: Poly oder Paraphonic (gemeinsames Filter für alle Noten)
- Envelope Mode: Analog Fast (Default), Digital Fast, Analog Slow, Digital Slow; Slow nutzt Surges Zwei-Minuten-Zeitbereich
- Master Volume oben rechts in der Titelzeile (Default -6 dB), Pegelanzeige
  ganz rechts (immer grün; grüner Querbalken bei Übersteuerung), Pan Spread
  (Default 0)


## UI-Layout (JSON)

Jede Sektion des Interfaces wird aus einer JSON-Datei aufgebaut:

```
%USERPROFILE%\Documents\polyPlaits\ui\*.json
```

Eine Datei pro Sektion: `voices`, `filter`, `filterEnv`, `ampEnv`, `lfo`,
`lfo2`, `voiceHold`, `amp`, `macroOsc`, `modMatrix`, `scope`. Dazu kommt
`settings.json` mit den Texten des Optionen-Dialogs (`title`, `theme`,
`valueLabels`, `hint`, `atari`, `inverse`, `dark`, `hidden`, `dragging`,
`folder`, `rescan`, `openFolder`, `reload`, `close`); fehlende Eintraege
werden durch die Defaults ersetzt.

Verhalten:

- Fehlt eine Datei, wird sie beim Start aus der eingebauten Default-Spec
  geschrieben.
- Dateien mit aelterer `version` (aktuell 33) werden ueberschrieben.
- **Reload UI** im Optionen-Dialog liest die Dateien neu, ohne Neustart.
- Theme und Zahlenmodus gehoeren zum Plugin-State, nicht in die Sektionen.
- Keine Style-Overrides: Schriftgroessen, Farben und Reglergroessen sind fest
  im Code (11 px fett fuer Titel, 13 px fuer Beschreibungen; Regler 47 px,
  Mod-Matrix 24 px).

### Sektion

```json
{
  "id": "filterMods",
  "title": "FILTER MODS",
  "column": 2,
  "height": 334,
  "spaceAfterSectionTitle": 80,
  "children": []
}
```

| Feld | Bedeutung |
|---|---|
| `id` | Sektions-ID, muss zum Code passen |
| `title` | Titel im Rahmen (GROSSBUCHSTABEN) |
| `height` | Hoehe des Rahmens |
| `spaceAfterSectionTitle` | Abstand zwischen Titel und erstem Element |
| `children` | Liste der Knoten |

Die Position einer Sektion im Fenster (Spalte und y-Wert) legt der Code fest;
aus der Datei kommen Hoehe, Titel und der Inhalt.

### Knoten

| `type` | Felder | Bedeutung |
|---|---|---|
| `slider` | `parameter`, `text`, `showTitle`, `height` | horizontaler Regler |
| `knob` | `parameter`, `text` | einzelner Drehregler |
| `knobRow` | `parameters`, `labels`, `height` | Reihe gleich breiter Regler |
| `knobGrid` | `parameters`, `labels` | 2-spaltiges Raster |
| `vSliderRow` | `parameters`, `labels` | vertikale Regler |
| `toggle` | `parameter`, `text` | Umschalter |
| `choice` | `parameter`, `text`, `showTitle` | Dropdown |
| `title` | `text`, `textFrom`, `componentId` | Titelzeile (11 px fett) |
| `description` | `text`, `textFrom` | Beschreibung (13 px) |
| `component` | `componentId` | im Code erzeugtes Widget |
| `componentRow` | `componentId` | wie `component`, in einer Reihe |
| `custom` | `componentId` | kompletter Layout-Hook |

Gemeinsame Felder: `height` (Hoehe des Knotens) und `spaceBefore` (Abstand zum
Vorgaenger).

`textFrom` bindet einen Text an eine dynamische Quelle; der Editor loest sie
ueber `resolveText` auf:

- `model.description`
- `model.harmonics`, `model.timbre`, `model.color`, `model.morph`

Beim Modellwechsel ruft der Editor `refreshTexts()` der Sektion auf.

`custom`-Hooks:

| Hook | Bedeutung |
|---|---|
| `modelRow` | Modelldropdown und Pfeile (Macro OSC) |
| `modMatrix` | Tabelle mit fünf Zeilen; Spaltenkoepfe aus `labels` |
| `scope` | Zeichenflaeche |

## Gemeinsames Theme

Farbpalette, Theme-Zustand, `MacroSixSlider`, `SquareLookAndFeel` und
`styleComponentForTheme` liegen in:

```
..\shared\UiTheme.h
```

Änderungen dort werden nach einem Rebuild von beiden Projekten
(polyBraids und polyPlaits) übernommen.

## Abhängigkeiten

- `vendor/JUCE` — JUCE 8.0.15 (AGPL)
- `vendor/eurorack` — Plaits + stmlib (MIT), 48-kHz-DSP
- `vendor/sst-filters` — Surge-Filter (GPL-3.0)
- `vendor/sst-basic-blocks` — SIMD-/DSP-Basics für sst-filters (GPL-3.0)

## Lizenz

Plaits/stmlib: MIT. sst-filters/Surge: GPL-3.0. JUCE: AGPL.
Das Gesamtprojekt ist damit **GPL-3.0**; Quellcode muss verfügbar bleiben.

Die Modell- und Reglerbeschreibungen orientieren sich am Plaits-Manual von
Mutable Instruments (CC BY-SA 4.0).
