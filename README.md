# SFDSP – latenzfreier NT-SF1-Abhördecoder (AAX Native + DSP)

## Aufbau
| Datei | Läuft auf | Inhalt |
|---|---|---|
| `src/SFCore.h/.c` | Host **und** HDX | Algorithmus: A→B-Matrix, 2 Biquads pro B-Kanal, Decoder-Matrix mit Glättung, LFE-Tiefpass. Reines C89, kein malloc, keine libm in der Schleife. |
| `src/SFCoeffs.h/.cpp` | nur Host | Rechnet aus Parametern den `SFCoeffs`-Block (Kapselzuordnung, Montage, Rotation, Pattern, Layout, Shelves, Gain). |
| `tools/sftest.cpp` | Host | Selbsttest und Offline-Render von A-Format-WAVs. |

## Bauen und testen
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/sftest selftest
./build/sftest render aformat.wav out_714.wav --layout 714 --pattern 0.5 --mount upright
```

## AAX-Wrapper (`aax/`)
Aufgebaut wie PreampCtrl (Data-In-Ports, `AlgEntry`, TI-DLL).

| Datei | Inhalt |
|---|---|
| `SFDSP_Defs.h` | IDs, Parameter-IDs |
| `SFDSP_Alg.h` | Kontext: Bypass-Port, Koeffizienten-Port (`SFCoeffs`), Private Data (`SFState`), Audio, Buffergröße |
| `SFDSP_AlgProc.cpp` | Process- und Init-Callback (nativ + TI) |
| `SFDSP_Describe.*` | eine Komponente pro Spurformat, jeweils Native + TI |
| `SFDSP_Parameters.*` | Parameter, `GenerateCoefficients()` rechnet und postet den ganzen Block |

**Spurformat (wie beim Original):** Das Plugin lässt sich nur auf HOA-1st-Spuren laden; dort liegt das A-Format auf den Kanälen 1–4. Für jedes Ausgangsformat gibt es einen eigenen Eintrag im Insert-Menü, und das Plugin ändert das Spurformat:

| Eintrag | Ausgabe | Zusätzliche Parameter |
|---|---|---|
| Mono | 1 virtuelles Mikrofon nach vorn | – |
| Stereo | L/R | Stereo-Winkel |
| 5.1 / 7.1 / 5.1.4 / 7.1.4 | Lautsprecher-Decode | LFE (standardmäßig stumm) |
| AmbiX | B-Format ACN/SN3D, mit Rotation | kein Pattern |

**Bypass:** Die Kapseln 1..min(4, N) gehen durch, weitere Ausgänge sind stumm.

## Parameter
| Gruppe | Parameter |
|---|---|
| Eingang | **Eingang**: NT-SF1 (A-Format) / B-Format (FuMa, W X Y Z) / B-Format (AmbiX, W Y Z X). Kapselreihenfolge und Shelves wirken nur bei NT-SF1. |
| Mikrofon | Kapselreihenfolge, Montage, Drehung, Neigung, Seite |
| Virtuelle Mikrofone | **Pattern** (Hauptwert für alle) + **Pat Trim <LS>** pro Lautsprecher (−1…+1, wird addiert und auf Kugel…Acht begrenzt). Ab Stereo. Lautheit pro Kanal bleibt beim Ändern konstant. |
| Pegel | Gain, dazu für Surround: Pegel L+R, C, Lss+Rss (5.x: Ls+Rs), Lsr+Rsr, Ltf+Rtf, Ltr+Rtr, LFE. Je nur, wenn das Format die Lautsprecher hat. |
| Stereo | Stereo-Winkel |

Alle Pegel- und Pattern-Werte stecken in der Decoder-Matrix und kosten auf dem DSP keine zusätzlichen Zyklen.

## Build-Projekte
Alle drei Projekte sind Kopien der PreampCtrl-Projekte, ohne oscpack, Config und Page-Table.

| Plattform | Projekt | Erwarteter Ablageort |
|---|---|---|
| macOS | `MacBuild/SFMonitor-DSP/SFMonitor-DSP.xcodeproj` | `~/Documents/CA-dev/SFDSP`, SDK unter `~/Documents/CA-dev/avid/aax-sdk-2-9-0` |
| Windows | `WinBuild/vs/SFMonitor-DSP.sln` | beliebig, `AAX_SDK_ROOT` als Umgebungsvariable |
| TI (CCS 12.8) | `TI/SFDSP-TI` (Import als bestehendes Projekt) | `C:\dev\SFDSP`, SDK unter `C:\dev\avid\aax-sdk-2-9-0` |

**macOS:**
- Der SDK-Pfad steht in einer einzigen Build-Einstellung `AAX_SDK_ROOT` auf Projektebene.
- Nur `AAX_Exports.cpp` ist relativ referenziert. Wenn SFDSP woanders liegt, diese eine Datei neu verknüpfen.
- Die TI-DLL `TI/SFDSP_MM_TI.dll` wird nach `Contents/Resources` kopiert.
- PACE-Signierung wie bei PreampCtrl, aber mit Platzhalter-wcguid. Solange der Platzhalter drinsteht, wird das Signieren mit einer Warnung übersprungen.

**Windows:**
- Pre-Build ruft `CreatePackage.bat` aus dem SDK auf.
- Post-Build kopiert `..\..\TI\SFDSP_MM_TI.dll` nach `Resources`. Bei PreampCtrl zeigt der Post-Build auf `TI\bin\Release`, das TI-Projekt kopiert die DLL aber nach `TI\`. Hier ist das vereinheitlicht.

**TI:**
- `SFDSP_MM_TI.cpp` bindet `SFDSP_AlgProc.cpp` und `SFCore.c` per `#include` ein. Die beiden dürfen nicht zusätzlich als eigene Quellen kompiliert werden; Release schließt `SFDSP_AlgProc.cpp` aus, wie bei PreampCtrl.
- Include-Pfade zeigen auf `aax/` und `src/`. Die DLL landet nach dem Build in `TI/SFDSP_MM_TI.dll`.
- `main.c` und die Compiler-/Linker-cmd-Dateien kommen unverändert aus deinem PreampCtrl-Setup.

**Native:** `SFCoeffs.cpp` gehört nur ins Native-Projekt, nie ins TI-Projekt.

## Offene Punkte
1. **Kapselreihenfolge des NT-SF1 prüfen.** Standard ist FLU, FRD, BLD, BRU. Lässt sich mit `--order` umstellen.
2. **Montage-Konventionen** (inverted, end-fire) mit dem echten Mikro und der Markierung am Gehäuse verifizieren.
3. **Shelf-Werte** stehen auf 0 dB. Per Vergleich mit dem RØDE-Plugin abgleichen. Biquad 1 pro Kanal ist für eine spätere Kalibrierung reserviert.
4. Folgende Namen kommen nicht in PreampCtrl vor und sind gegen die eigene SDK-Version zu prüfen:
   - die Stem-Formate `AAX_eStemFormat_5_1_4`, `_7_1_4`, `_7_1_DTS` und `_Ambi_1_ACN`
   - die Properties `AAX_eProperty_NativeInstanceInitProc` und `AAX_eProperty_TIInstanceInitProc`
   - `AddPrivateData` und `GetValueAsFloat`
   - die Kategorie `AAX_ePlugInCategory_SoundField`
5. TI-Zykluszahlen sind Platzhalter (1000/100). Messen und eintragen.
6. **PACE:** Für das neue Produkt eine eigene wcguid anlegen und im Xcode-Skript eintragen.
7. **Manufacturer-ID** festlegen (siehe `SFDSP_Defs.h`).
8. Denormals: Auf Intel/ARM im Wrapper FTZ/DAZ setzen. Auf dem C672x ist das unkritisch.
