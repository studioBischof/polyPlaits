# polyPlaits

VST3-/Standalone-Instrument auf Basis von Mutable Instruments **Plaits** mit
Surge-**K35**-Filter und vollständiger Master-FX-Kette. Windows x64, JUCE 8,
MSVC 2026. **Version 1.0.5**.

## Änderungen 1.0.5

- **Filterpegel:** +6 dB Makeup für den OB-Xd-12-dB-Bandpass; Paraphonic nutzt
  denselben Equal-Power-Center-Gain wie Poly (kein +3-dB-Sprung mehr).
- **Wertanzeige:** gemeinsamer Formatter für Editor und Host; Einheiten für
  Cutoff, Drive, Amp Volume, Compressor-Zeiten, IR Low Cut und Wow/Flutter;
  0-100-Werte ohne Prozentzeichen.
- **Presets:** die aktuelle User-Bank ist die Factory-Bank; Einbettung als Zip,
  damit Unterordner beim Factory-Install erhalten bleiben.

## Änderungen 1.0.4

- **Eigene VST3-Class-ID**: polyPlaits verwendet jetzt `PLUGIN_CODE PPla`
  statt des mit polyBraids geteilten `PBrD`. Beide Plugins können parallel
  installiert und vom Host eindeutig unterschieden werden.
- Projekte, die polyPlaits 1.0.3 oder älter verwendet haben, müssen das Plugin
  nach dem Update einmal neu einfügen. Preset-Dateien sind nicht betroffen.

## Änderungen 1.0.3

- **Reset** unter den sechs Theme-Reglern: setzt TEXT + LINES + FILLS und
  BACKGROUND des aktuellen Themes auf die Palette-Defaults zurück, indem die
  gespeicherten `textBrightness`/`textSaturation`/`textTint`- und
  `backdropBrightness`/`backdropSaturation`/`backdropTint`-Keys des Themes
  entfernt werden. Der Button fluchtet rechts mit „While Dragging"; links
  steht der Hinweis „Theme adjustments are saved separately from the presets."
- **Flüssiges Ziehen** der Theme-Regler: `GuiSettingsOverlay` bündelt
  Slider-Schritte und wendet den Theme-Restyle höchstens ~60×/s an; der aktiv
  gezogene Regler wird während des Drags nicht mehr zurückgeschrieben.
  `gui-state.json` wird nur noch einmal pro Timer-Tick (150 ms) und beim
  Schließen des Editors geschrieben, nicht pro Slider-Schritt.

## Änderungen 1.0

- **Master FX** (`src/MasterFx.cpp/.h`): IR-Faltung, Mid/Side-Kompressor und
  Tape-Stufe (Hysterese, 30/15-IPS-Loss-Filter, Wow/Flutter) mit eigenem
  **MASTER FX CHAIN**-Overlay, Stage-Schaltern und Master-Bypass.
- **10-Slot-Mod-Matrix**: Quellen `ENV Amp`, `ENV Filter`, `ENV AUX`,
  `LFO1Ramp`, `LFO2Ramp` und die Rate-Varianten `LFO1/2`, `LFO1/4`,
  `LFO2/2`, `LFO2/4`; neue Tape-Ziele für Drive/Sat/Bias/In/Out und
  Wow/Flutter.
- Quellen und Ziele heißen jetzt `Sektion/Name` (`Env/ENV Amp`,
  `Filter/Cutoff`, `Tape/Drive`, …) und werden im Dropdown als sortierte
  Untermenüs angezeigt. Die gespeicherten Choice-Indizes bleiben stabil,
  damit alte Presets ihre Routings behalten.
- **Ruhigerer Chain-Text** (`setCalmText`), kompakte Chain-Box im Overlay,
  Init-Preset immer oben.
- Filter-Typ-/Kompensationswechsel mit kurzem Fade statt Knacksen;
  Saturation 0 blendet Hysterese (und DC-Blocker) aus, IPS Off den
  Kompensations-Shelf.
- Settings-Overlay mit Versionsanzeige, Projektlink und
  **THANKS TO THE OPEN SOURCE FROM**-Credits; „Reload UI" entfernt.
- Presets: Master-FX-Block in den Factory-Presets, Master aus; neue
  Defaults für IR (10 % Mix), Tape (Bias 0.5, Output-Null bei +15 dB),
  Flutter (Depth/Rate 0.30), IPS Off.

## Änderungen 0.7 / 0.7.2

- Mod-Matrix: pro Slot ein Schalter links neben SOURCE. Inaktive Slots werden
  grau und sind gesperrt; ihre Modulationsziele bleiben gespeichert.
- Neue Modulationsziele `Matrix/MOD1Am` … `Matrix/MOD10Am`: Damit lässt sich
  der Amount eines Matrix-Slots selbst modulieren (z. B. LFO → `MOD1Am`).
- Das Fenster lässt sich jetzt bis 900 × 514 px verkleinern; das komplette
  Layout skaliert weiterhin gleichmäßig.
- Mod-Matrix-Migration: `modMatrixOrder` 14 (neue Tape-Ziele angehängt;
  bestehende Choice-Indizes bleiben unverändert).

- 0.7.2: Scope-Kopfzeile rechtsbündig bis an den Rahmen, Trennlinie länger
  Richtung PRE; Aux-A/D/R und LFO2-Delay/Fade zeigen dieselben Einheiten
  wie Filter/Amp bzw. LFO1; Dokumentation und Screenshots aktualisiert.

- Build-Repos enthalten `shared/` als **Git-Subtree**; Klonen und ZIP-Download
  bauen ohne zusätzlichen Geschwisterordner (0.7.1).

- Dritte Hüllkurve **AUX ENVELOPE** (ENV AUX) mit eigenem A/D/S/R,
  Kurven-Buttons und Envelope-Mode; Umschalter FILTER ENVELOPE /
  AUX ENVELOPE in der Titelzeile, Zustand im Plugin-State.
- Mod-Matrix: neue Quelle und neues Ziel **ENV AUX**; Quelle **LFO** wurde
  zu **LFO1**; die Ziele LFO, LFO2 und Rate entfallen; neu sind
  **LFOR1/LFOR2** zur Regelung der LFO-Rate.
- Amount 100 % entspricht dem vollen normierten Parameterbereich des Ziels;
  LFOR1/LFOR2 fahren die Rate von 0,01 bis 50 Hz (0 % = Reglerwert).
- Sequencer-Schritte und alle Sustain-Regler in Prozent (0–100 %);
  Preset-Migration über `levelPercentOrder` (2).
- Mod-Matrix-Migration: `modMatrixOrder` 11 (ENV AUX einsortiert,
  alte LFO/LFO2/Rate-Ziele werden zu None, LFOR1/LFOR2 ergänzt).
- Curve-Slider: inaktive Shapes (Sine, Pulse, S&H, Random Smooth) komplett
  grau ohne Griff; Griff in Dark/Inverse dunkel und halbtransparent,
  in Atari hell.
- Titel-Schalter: beide Titel auf gemeinsamer Grundlinie, Verbindungslinie
  exakt auf der Schriftmitte.
- Scope-Kopfzeile: PRE/POST/LFO rechtsbündig, unter LFO folgt die Anzeige
  dem aktiven LFO1/LFO2-Tab.
- Layout: LFO-Sektion 328 px, Mod Matrix 264 px bei y=408; Voice Hold
  über Glide.
- Fix: Bei globalem LFO steuert nur noch die zuletzt ausgelöste Stimme die
  ENV-AUX-modulierte Rate; ausklingende Stimmen überschreiben sie nicht mehr.
- UI-Schema 41 (`filterEnv` ohne Titel, neue Sektion `auxEnv`).

## Status

- [x] Projektgerüst: CMake + JUCE 8.0.15, VST3 + Standalone
- [x] Plaits-DSP (48 kHz / 24-Sample-Blöcke) eingebunden
- [x] Master FX: IR-Faltung, Mid/Side-Kompressor, Tape mit Wow/Flutter,
      Stage-Schalter, Master-Bypass und eigenes Overlay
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
- [x] Filter-Typ-/Kompensationswechsel mit kurzem Fade (kein Knacksen)
- [x] Custom GUI: 5 Spalten, horizontale Slider, ADSR vertikal,
      Model-Dropdown als einspaltige Liste (Name links, Beschreibung rechts),
      Timbre-/Harmonics-/Morph-Subtext, Sättigungs-Dropdown unten in der Filter-Spalte;
      Modell-Auswahl zusätzlich per < / >-Buttons
- [x] Zweistufige Auswahl (Filter Mode, Osc Phase, Steal Mode,
      LFO Mode, LFO Sync) als einzeilige Toggle-Switches
- [x] Alle GUI-Texte skalieren mit der Fenstergröße
- [x] Zwei LFOs (LFO1/LFO2, per Titel-Switch umschaltbar): Sinus, Sägezahn
      auf/ab, Puls, Dreieck, S&H, Random Smooth, stufenlose Curve
      (außen/linear/innen) für Sägezahn und Dreieck, Rate bis 50 Hz,
      Delay, Fade-in/out,
      Amount auf Cutoff und Amp, Poly/Mono, Sync und freilaufender Free-Modus
- [x] Noise-Regler: Mitte 0, links Pink Noise (-50), rechts White Noise (+50), fein um 0,
      folgt Amp- und Filter-ADSR (Attack/Decay/Sustain/Release)
- [x] Tuning: globales Preset-Tuning -2..+2 Oktaven, Anzeige in
      Halbtönen (-24..+24), Default 0; im Knopf nur die Zahl
- [x] Fine Tuning: ±100 Cent (Default 0) zum Feinstimmen
      gegen andere Instrumente; im Knopf nur die Zahl
- [x] Latch/Kill in der VOICE HOLD-Sektion (Spalte 5): gehaltene Noten werden
      gespeichert, ein neuer Akkord nach vollständigem Loslassen ersetzt sie;
      Kill leert den Speicher
- [x] Modmatrix: 10 Slots; Sources Ctrl/AT, Env/ENV A, Env/ENV F,
      Env/ENV AUX, LFO/LFO1, LFO/LFO2, Ctrl/MODW, Rand/RAND, Seq/SEQ,
      Seq/SEQ T, Ctrl/VEL sowie LFO1/2, LFO1/4, LFO2/2, LFO2/4; Ziele u. a.
      Amp, Cutoff, Detune, Harmonics, LFO1Ramp/LFO2Ramp, Tape und
      Matrix/MOD1Am … MOD10Am; nach Sektion gruppierte Untermenüs
- [x] Step-Sequencer mit SeqT-Notenmodus und optionalem DAW-Sync
      (Transport + BPM-Rate)
- [x] Amp-ADSR (A/D/S/R) zusätzlich zum Filter-ADSR
- [x] Aux-ADSR als dritte Hüllkurve (ENV AUX), über den Titel-Schalter
      FILTER ENVELOPE / AUX ENVELOPE erreichbar
- [x] Sequencer-Schritte und Sustain-Regler in Prozent (0–100 %)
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
      ein erneuter Klick stellt die vorherige Fenstergröße wieder her
- [x] Filtermodus Poly/Paraphonic: ein gemeinsames Filter für alle Noten
- [x] Master Volume oben rechts in der Titelzeile
- [x] Bipolare Regler (EG Amount, Velocity, Keytrack, LFO Amount,
      LFO > Amp, Mod-Matrix): Mittelmarkierung und Doppelklick = 0
- [x] Pegelanzeige ganz rechts neben dem Master-Slider (in Dark/Inverse
      grün, in Atari grau; der Querbalken hält Übersteuerung kurz fest)
- [x] Beschriftungstexte linksbündig; ADSR-Buchstaben mittig unter den Reglern,
      A/D/R-Anzeige 0-100 (Reglerposition), Sustain in Prozent,
      ADSR-Zeiten logarithmisch 3,9 ms - 32 s wie im Surge-Original
- [x] Preset-System in der Titelzeile: Datei-Dropdown + Save/Save As;
      Rescan und Open Folder liegen im Settings-Overlay unter FOLDER
      (neues Preset mit Namensabfrage, Überschreiben mit Nachfrage)
- [x] Undo/Redo-Pfeile links in der Titelzeile für Parameteränderungen
- [x] Scope: klanggetriggert, Umschalter PRE/POST/LFO;
      Klick irgendwo ins Scope schaltet weiter, unter LFO wird der aktive
      LFO1/LFO2-Tab angezeigt und als Kurve gezeichnet; Trigger mit hoher
      Hysterese für stabile
      Bilder auch bei komplexen Plaits-Wellenformen; vor der ersten Note läuft
      eine zufällige, kursive Begrüßung (HELLO, HALLO, HOLA, CIAO, OLÁ, HEJ,
      BONJOUR, SALUT, AHOJ, HEI, CZEŚĆ, MERHABA) von rechts nach links durchs
      Scope
- [x] NaN/Inf-Absicherung im Audio-Pfad: `std::isfinite`-Prüfung am Ausgang
      (nicht-endliche Samples werden genullt statt an den Host gegeben);
      bei Erkennung werden laufende Filterzustände zurückgesetzt (Voice- und
      Paraphonic-Filter), damit sich NaN nicht dauerhaft im rekursiven
      Zustand festsetzt; Scope-Buffer wird beim Auslesen bereinigt
- [ ] Installer

## Build

```powershell
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 18 2026" -A x64
& $cmake --build build --config Release --target MacroSix_VST3 MacroSixRender --parallel 8
```

Der fertige VST3-Bundle liegt unter `build/MacroSix_artefacts/Release/VST3/polyPlaits.vst3`.
Der Build deployt automatisch nach `../VST3/polyPlaits.vst3`.

### Alte VST-Builds

Mit jedem Deploy wird das vorhandene ältere Bundle gelöscht, damit nur der
aktuelle Stand im `VST3`-Ordner liegt. Ist das Bundle gerade von der DAW
geladen, lockt Windows die DLL: Dann wird es als `polyPlaits.vst3.old`
beiseitegelegt (nur bei ebenfalls gelocktem `.old` mit Zeitstempel). Nicht mehr
gelockte Altlasten werden beim nächsten Build entfernt. Nach dem Schließen der
DAW bleiben so nur der zuletzt geladene (gelockte) Stand und der neue Build
übrig.

Manuell aufräumen (nur bei geschlossener DAW):

```powershell
Remove-Item -Recurse -Force ..\VST3\*.vst3.old*
```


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
- Harmonics, Timbre, Morph: -1…+1 (Default 0), Modulationsziele
  der Mod-Matrix; die Regler zeigen den Rohwert (-1,000…+1,000)
- Cutoff, Resonance, Velocity und Pan Spread werden auf einer 0-100-Skala
  angezeigt (Keytrack: -100…+100 %, Cutoff mit 2 Nachkommastellen);
  LFO Delay/Fade in/out werden in Millisekunden angezeigt
- LFO Rate: 0.010-50.000 Hz, Anzeige in Hz
- Sequencer Rate: 0.100-50.000 Hz, Anzeige in Hz (wirksam auf 0,05-40 Hz begrenzt)
- Sequencer-Schritte: 0-100 % (Default 50 %); getaktet über die Sequencer-Rate
- Filtertyp: LP K35, LP Vintage Ladder, LP/HP/BP/N OB-Xd 12 dB,
  LP OB-Xd 24 dB, LP Diode Ladder, HP K35
- Drive (0-100): Pre-Filter-Gain bis +18 dB (wie "Drive" im Surge-VCF)
- K35-Sättigung: No / Mild / Moderate / Heavy / Extreme (Default Moderate)
- Vintage-Ladder-Compensation: Type 1-3 Compensated zuerst,
  dann Type 1-3 ohne Compensation
- OB-Xd 12 dB: Standard / Pushed; OB-Xd 24 dB: 6/12/18/24 dB, 24 dB Legacy
  HP/BP OB-Xd-Cutoff: 20 Hz-2 kHz über den vollen Reglerweg, Mitte ca. 500 Hz
- Keytrack (-100…+100 %, Default +100 %, negativ = invertiert),
  Filter EG Amount (-100…+100 %, Default +50 %)
- Velocity → Cutoff (-100…+100 %, Default +27 %), bipolar
- Filter Attack/Decay/Sustain/Release (Default 4 ms / 428 ms / 30,7 % / 204 ms)
- Amp Attack/Decay/Sustain/Release (Default 180 ms / 76 ms / 26,8 % / 746 ms)
- Aux Attack/Decay/Sustain/Release (Default 4 ms / 428 ms / 30,7 % / 204 ms)
  A/D/R: 3,9 ms-32 s logarithmisch wie Surge; Anzeige 0-100 = Reglerposition
  (Mitte = 50), Sustain in Prozent (0-100 %). Zwischen den Fadern sitzen drei
  Kurven-Buttons (Attack, Decay, Release), die per Klick Linear / Curve Up /
  Curve Down durchschalten. Digital nutzt Surges Shape-Werte; Analog behält
  seine native Kurve und wird von Up/Down zusätzlich gewölbt.
- LFO1/LFO2: Shape (Sine/Saw up/Saw down/Pulse/Triangle/S&H/Random Smooth),
  Curve stufenlos (außen/linear/innen für Saw und Triangle;
  bei anderen Shapes inkl. Pulse ausgegraut),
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
- Modmatrix: 10 × Source (None, Ctrl/AT, Env/ENV A, Env/ENV F, Env/ENV AUX,
  LFO/LFO1, LFO/LFO2, Ctrl/MODW, Rand/RAND, Seq/SEQ, Seq/SEQ T, Ctrl/VEL,
  LFO/LFO1/2, LFO/LFO1/4, LFO/LFO2/2, LFO/LFO2/4), Destination (None,
  Level/Amp, Filter/Cutoff, Env/ENV A, Env/ENV AUX, Env/ENV F, Osc/Fine,
  Osc/Harmonics, LFO/LFO1Ramp, LFO/LFO2Ramp, Osc/Morph, Osc/Noise,
  Seq/Notes, Level/Pan, Seq/Pitch, Seq/Range, Filter/Resonance, Osc/Timbre,
  Seq/Time, Osc/Trigger, Tape/Drive, Tape/Sat, Tape/Bias, Tape/In, Tape/Out,
  Tape/Wow Depth, Tape/Wow Rate, Tape/Wow Var, Tape/Wow Drift,
  Tape/Flut Depth, Tape/Flut Rate, Matrix/MOD1Am … Matrix/MOD10Am),
  Amount −100…+100 %, Mittelstellung bei 0 markiert;
  LFO1Ramp/LFO2Ramp regeln die LFO-Rate über den vollen Parameterbereich
  (0,01–50 Hz bei 0…100 %); die Auswahllisten erscheinen als nach Sektion
  gruppierte, alphabetisch sortierte Untermenüs
- Master FX: AMP Volume (0-2, Default 1), IR Mix (0-50 %, Default 10 %),
  IR Pre-Delay (0-50 ms, Default 15 ms), IR Low Cut (20-1000 Hz, Default
  53 Hz); Compressor Mid/Side mit Threshold (-30…0 dB), Ratio (1-10),
  Attack (1-100 ms), Release (10-1000 ms) und Makeup (-12…+24 dB);
  Tape Drive/Saturation/Bias (0-1), Tape In (-20…+20 dB), Tape Out
  (-5…+35 dB), Wow/Flutter Depth/Rate, Wow Variance/Drift, Wow/Flutter Sync
  und Tape Speed (Off/30 IPS/15 IPS)
- SEQ T: löst nur bei den Zielen Notes oder Pitch eigene Noten aus; die
  Step-Werte steuern die Pitch-Offsets (±24 Halbtöne bei Amount 100 %), die
  zuletzt gespielte Taste ist der Root (ohne Taste C4). Auf anderen Zielen
  wirkt SEQ T nur als Modulationsquelle, bei None passiert nichts
- Sequencer Sync: der Sync-Button startet und stoppt den Sequencer mit der
  DAW-Timeline (Transport-Start setzt ihn auf Step 1 zurück) und synct die
  Rate an das Host-BPM; der Rate-Regler wird dann zur Division
  128/1…1/128 (langsam → schnell)
- Trigger: löst bei steigender Modulationsflanke einen Oszillator-Retrigger aus
- Scope: Umschalter PRE/POST/LFO (Default PRE), aktiver Teil fett
  hervorgehoben; Klick irgendwo ins Scope schaltet weiter; unter LFO wird
  der aktive LFO1/LFO2-Tab angezeigt
- Voices 1-24 (Default 12), Unison 1-8 (Default 1, auf Voices begrenzt),
  Detune 0-100 Cent (Default 0, als Spanne über den Unison-Stack);
  jede Note belegt so viele Stimmen, wie Unison angibt, der Pegel wird mit
  1/√Unison kompensiert
- Steal Mode: Current oder Retrigger (Default Retrigger)
- Osc Phase: Retrigger (Phase bei Note-On zurücksetzen) oder Free (weiterlaufen)
- Velocity → Amp (-100…+100 %, Default +100 %): 0 % = aus,
  negativ = invertiert; 100 % = volle Velocity-Abhängigkeit
- Filter Mode: Poly oder Paraphonic (gemeinsames Filter für alle Noten)
- Envelope Mode: Filter-, Amp- und Aux-Hüllkurve haben je einen eigenen Mode:
  Analog Fast (Default), Digital Fast, Analog Slow, Digital Slow; Slow nutzt
  Surges Zwei-Minuten-Zeitbereich
- Master Volume oben rechts in der Titelzeile (Default -6 dB), Pegelanzeige
  ganz rechts (in Dark/Inverse grün, in Atari grau; Querbalken bei
  Übersteuerung), Pan Spread (Default 0)


## UI-Layout (JSON)

Jede Sektion des Interfaces wird aus einer JSON-Datei aufgebaut:

```
%USERPROFILE%\Documents\polyPlaits\ui\*.json
```

Eine Datei pro Sektion: `voices`, `filter`, `filterEnv`, `auxEnv`, `ampEnv`,
`glide`, `lfo`, `lfo2`, `voiceHold`, `amp`, `macroOsc`, `modMatrix`,
`filterMods`, `scope`. Dazu kommt
`settings.json` mit den Texten des Optionen-Dialogs (`title`, `theme`,
`valueLabels`, `hint`, `atari`, `inverse`, `video`, `dark`, `textStyle`,
`backdrop`, `brightness`, `saturation`, `tint`, `themeHint`, `reset`, `hidden`,
`dragging`, `folder`, `rescan`, `openFolder`, `close`); fehlende Eintraege
werden durch die Defaults ersetzt.

Verhalten:

- Fehlt eine Datei, wird sie beim Start aus der eingebauten Default-Spec
  geschrieben.
- Dateien mit aelterer `version` (aktuell 41) werden ueberschrieben.
- Eine aeltere `settings.json`-Version wird beim Start mit den aktuellen
  Default-Texten neu geschrieben (aktuell Schema 9).
- Theme und Zahlenmodus gehoeren zum Plugin-State, nicht in die Sektionen.
- Keine Style-Overrides: Schriftgroessen, Farben und Reglergroessen sind fest
  im Code (11 px fett fuer Titel, 13 px fuer Beschreibungen; Regler 47 px,
  Mod-Matrix 24 px).

### Sektion

```json
{
  "id": "filterMods",
  "title": "FILTER MODS",
  "height": 302,
  "spaceAfterSectionTitle": 32,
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
| `vSliderRow` | `parameters`, `labels`, `curveParameters` | vertikale Regler; `curveParameters` (3) fügt Kurven-Schalter dazwischen ein |
| `curveSwitch` | `parameter` | einzelner Kurven-Schalter |
| `toggle` | `parameter`, `text` | Umschalter |
| `choice` | `parameter`, `text`, `showTitle` | Dropdown |
| `title` | `text`, `textFrom`, `componentId` | Titelzeile (11 px fett) |
| `description` | `text`, `textFrom` | Beschreibung (13 px) |
| `component` | `componentId` | im Code erzeugtes Widget |
| `componentRow` | `parameters` | mehrere Komponenten in einer Reihe |
| `custom` | `componentId` | kompletter Layout-Hook |

Gemeinsame Felder: `height` (Hoehe des Knotens) und `spaceBefore` (Abstand zum
Vorgaenger).

### Wertanzeige in Reglern

- Slider und grosse Rotary-Regler zeigen den formatierten Wert inkl. Einheit
  (z. B. `50.00 %`, `601 ms`, `813 Hz`).
- Kleine Rotary-Regler (`knobRow`/`knobGrid`, z. B. COARSE/FINE) zeigen nur die
  Zahl. Der 36-px-Wert im Knopf bietet keinen Platz fuer `st`/`ct`; die Einheit
  steht im Titel bzw. in der Host-Parameterliste.
- Prozentwerte stehen ohne `%`-Zeichen; die 0-100-Skala ist selbsterklaerend.
- Die Host-Parameterliste behaelt immer die vollstaendige Einheit.

`textFrom` bindet einen Text an eine dynamische Quelle; der Editor loest sie
ueber `resolveText` auf:

- `model.description`
- `model.harmonics`, `model.timbre`, `model.morph`

Beim Modellwechsel ruft der Editor `refreshTexts()` der Sektion auf.

`custom`-Hooks:

| Hook | Bedeutung |
|---|---|
| `modelRow` | Modelldropdown und Pfeile (Macro OSC) |
| `glideRow` | Glide-/Always-Schalter und Time-Regler |
| `modMatrix` | Tabelle mit bis zu zehn Zeilen; Spaltenkoepfe aus `labels` |
| `scope` | Zeichenflaeche |

## Gemeinsames Theme

Farbpalette, Theme-Zustand, `MacroSixSlider`, `SquareLookAndFeel` und
`styleComponentForTheme` liegen im Unterverzeichnis:

```
shared\UiTheme.h
```

Die Kopie in jedem Projekt stammt aus dem gemeinsamen `polyShared`-Repo und
wird per `git subtree pull` aktualisiert.

## Abhängigkeiten

- `vendor/JUCE` — JUCE 8.0.15 (AGPL)
- `vendor/eurorack` — Plaits + stmlib (MIT), 48-kHz-DSP
- `vendor/sst-filters` - Surge-Filter (GPL-3.0)
- `vendor/sst-basic-blocks` - SIMD-/DSP-Basics für sst-filters (GPL-3.0)

## Credits

polyPlaits baut auf Open-Source-Arbeit auf. Das Settings-Overlay listet diese
Projekte unter **THANKS TO THE OPEN SOURCE FROM**:

- **JUCE 8** - AGPLv3 / kommerzielle JUCE-Lizenz
- **Mutable Instruments Plaits & stmlib** - MIT
- **Surge Synth Team sst-filters & sst-basic-blocks** - GPLv3
- **Jatin Chowdhury - ChowTape / AnalogTapeModel** - GPLv3

## Lizenz

Plaits/stmlib: MIT. sst-filters/Surge: GPL-3.0. JUCE: AGPL.
Das Gesamtprojekt steht unter der **GNU Affero GPL v3 (AGPL-3.0)**; der
Quellcode muss verfügbar bleiben.

Die Modell- und Reglerbeschreibungen orientieren sich am Plaits-Manual von
Mutable Instruments (CC BY-SA 4.0).
