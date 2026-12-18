# GrainForge 2.3 – Granulizer / Chopper (VST3)

Windows 11 + FL Studio. Instrument-Plugin (MIDI rein, Stereo-Audio raus).

## .vst3 bauen (ohne lokale Tools): GitHub Actions
1. Neues (privates) GitHub-Repository anlegen, den Inhalt dieses Ordners hochladen (Branch `main`).
2. Tab **Actions** -> "Build GrainForge VST3 (Windows)" laeuft automatisch (ca. 10-15 Min.), oder manuell per **Run workflow**.
3. Im fertigen Lauf unter **Artifacts** `GrainForge-VST3-Windows` herunterladen und entpacken (`GrainForge.vst3`).
4. Optional: Tag `v2.3.0` pushen -> der Workflow haengt die ZIP zusaetzlich als **Release** an.

## .vst3 lokal bauen
Visual Studio 2022 (C++-Desktopentwicklung), CMake und Git installieren, dann `build_windows.bat`.

## Installieren
`GrainForge.vst3` (ein Ordner) nach `C:\Program Files\Common Files\VST3\` kopieren.
FL Studio: Plugin-Manager -> "Find installed plugins" (Rescan). Plugin erscheint als **GrainForge** (Instrument).

## GrainForge 2.0 – Update-Stand
- Natur-inspiriertes UI mit Waldgrün, warmen Erdtönen und hellem Text.
- Separate Tabs für **Grain** und **Chop**.
- Sechs LFOs mit Sine, Triangle, Saw, Square, Sample & Hold und Random.
- Rechtsklick auf unterstützte Modulationsregler: **Reset to default** oder Verbindung zu einem der sechs LFOs.
- Reverb verarbeitet Audioblöcke in begrenzten Teilblöcken, damit der interne Scratch-Puffer nicht überschrieben wird.
- Projektversion auf 2.0.0 angehoben.

## Bedienung
* **Grain- und Chop-Tabs:** Sample/One-Shot auf die Waveform ziehen (oder "Load..."). Die Tabs schalten den jeweiligen Engine-Modus automatisch um.
  * Mode *Granular*: Noten transponieren (C3 = Originalton), Position/Size/Density/Spray/Pitch/Scan/Window/Reverse.
  * Mode *Chop*: Sample wird in N gleiche Slices geteilt, Die Root-Note (Standard MIDI 60 = C3) ist Slice 1, die naechste Taste Slice 2 ...
  * **Dry** = Original-Sample, unbearbeitet. **Wet Mix** 0-100 % blendet die Grain-Schicht (inkl. Effekte) dazu.
* **Effects:** Distortion, Bitcrusher (+Lossy), Spectral, Phaser, Flanger, Delay (host-BPM-synchron), Reverb – wirken nur auf Wet.
* **Texture:** Foley-Datei und generierte Noises (White/Pink/Brown/Vinyl/Rain/Wind) werden in den Wet-Pfad gemischt.
* **LFOs / Misc:** 6 LFOs mit frei waehlbarem Ziel (Position, Size, Density, Pitch, Spray, Filter, Wet Mix, Drive, Delay-/Reverb-Mix).
* **Filter:** 2 SVF-Filter (LP/HP/BP), seriell oder parallel, nur Wet.


## GrainForge 2.0 – Erweiterungsstand

In dieser Revision wurden folgende Grundlagen ergänzt:

- Vollständige ADSR-Parameter (Attack, Decay, Sustain, Release) für die Voice-Hüllkurve.
- Einstellbare MIDI-Root-Note und globales Sample-Keytracking; Chopper-Slices werden relativ zur Root-Note zugeordnet.
- Sample-BPM und ein BPM-abhängiger Granular-Scan-Faktor (Host-BPM wird aus der DAW gelesen).
- Neue Dynamics-Sektion mit Standard-Kompressor und einer **broadband OTT-inspirierten** Kennlinie.
- Einfacher 3-Band-Tone-EQ.
- BPM-synchronisierte Stutter-Wiederholung.
- Neue Bedienelemente in den bestehenden Grain-, Chop-, Texture- und Effects-Tabs.

### Noch nicht vollständig umgesetzt

Diese Revision ist eine erste funktionsfähige Ausbaustufe, keine abgeschlossene Implementierung aller ursprünglich gewünschten Funktionen:

- Das Sample-System besitzt weiterhin einen Haupt-Sample-Slot plus einen Foley-Slot. Mehrere frei ladbare, unabhängig editierbare Layer/Sample-Slots benötigen eine größere Architekturänderung.
- Der OTT-inspirierte Modus ist aktuell broadband und **kein echter 3-Band-Multiband-Kompressor**.
- Der Stretch-Regler beeinflusst den Granular-Scan und ist **kein vollständiger pitch-erhaltender Phase-Vocoder-Time-Stretch**.
- Foley und Noise teilen derzeit die Voice-Hüllkurve; separate ADSR-Hüllkurven pro Foley-/Noise-Layer sind noch offen.
- EQ und Dynamics sind einfache DSP-Grundimplementierungen und sollten vor einem Release durch Hörtests, Pegeltests und CPU-/Stabilitätstests validiert werden.

### Build

Unter Windows mit Visual Studio 2022 und CMake:

```bat
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target GrainForge_VST3 --parallel
```

Alternativ baut der vorhandene GitHub Actions Workflow das VST3-Artefakt nach einem Push.


## GrainForge 2.2 – Rhythm & Workflow

- Tempo-following sync for LFO, Phaser and Flanger rates. Right-click a supported rate knob and choose Free or a Straight / Dotted / Triplet note division.
- Delay and Stutter expose Straight / Dotted / Triplet timing divisions.
- Per-effect output gain trims for Compressor, EQ, Stutter, Distortion, Bitcrusher, Spectral, Phaser, Flanger, Delay and Reverb.
- Save Preset / Load Preset buttons store the complete parameter state and sample file paths in `.gfpreset` XML files.
- Chopper Autochop can be enabled or disabled, with Beat, Dotted Beat, Triplet Beat and offline transient-candidate modes, plus Low / Medium / High slice density.

Presets store sample paths, not copies of the audio files. Keep the referenced sample files in place when moving presets to another computer.


## GrainForge 2.3 – Polish & Tempo-Sync fuer alle Zeit-Regler

**Rechtsklick-Menue** (alle Regler): *Reset to default*, *Tempo Sync* und *Connect to LFO* (nochmal waehlen = trennen).
- *Tempo Sync* -> **Free**, **Straight (on beat)**, **Dotted**, **Triplet**, jeweils mit Notenwert 4/1 ... 1/64. Verfuegbar fuer alle Zeit-/Raten-Regler: Grain Size, Density, Attack/Decay/Release, LFO-Raten, Phaser/Flanger-Rate, Delay-Time, Stutter-Time, Reverb Decay/Pre-Delay, Comp-Release. Im Sync-Modus zeigt der Regler (gelb) den Notenwert; Ziehen oder Mausrad wechselt den Notenwert. Synchrone LFOs/Stutter rasten auf den Takt der DAW ein.
- Schalter und Auswahlfelder: Rechtsklick = *Reset to default* (schaltet nicht mehr um).
- Zahlen werden mit hoechstens 2 Nachkommastellen angezeigt und gespeichert; 0..1-Regler erscheinen als Prozent.
- Mehr LFO-Ziele (Width, Window, Reverse, Scan, Filter-Res, Filter 2, Master, Noise/Foley-Level, Delay-Feedback, Reverb-Size, Phaser-/Flanger-Depth u.a.). Verbundene Regler zeigen ein "L1"-Kennzeichen.

**Fehler behoben:** Stutter wiederholte nichts (war ein 2-s-Delay) -> echter Beat-Repeat; EQ-Mid hatte keine Wirkung -> echte Biquad-Baender; Tab-Wechsel (z.B. Effects) schaltete den Chop-Modus ab; NaN/Stille-Absturz beim Bitcrusher "Lossy"; Rechtsklick schaltete Schalter um; "Random"-LFO war identisch zu Sample&Hold; Foley-Pitch im Chop-Modus quadriert; Grain-Lautstaerke bei hoher Dichte; Stimmen-Klicks beim Ueberlauf der Polyphonie; Chop-Anzeige zeigte bei Autochop falsche Slices; Dialoge konnten nach Schliessen des Editors abstuerzen; grosse Dateien blockierten die Oberflaeche (jetzt Hintergrund-Laden).
**Glaettung:** Mix, Master und alle Effekt-Gains/Mixe laufen als Rampen, Effekte blenden beim Ein-/Ausschalten ueber 10 ms, Hermite-Interpolation, Sustain-Pedal (CC64).
**Kompatibilitaet:** Alte Presets/Projekte werden automatisch migriert (Attack/Decay/Release jetzt in ms).
