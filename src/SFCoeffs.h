// SFCoeffs - Host-seitige Berechnung des SFCoeffs-Blocks aus Parametern.
// Laeuft nur nativ (GUI-/Host-Thread), nie auf dem DSP.
#pragma once

#include "SFCore.h"

namespace sf {

// Kapselrichtungen des Tetraeders (SoundField-Konvention)
enum class Capsule { FLU, FRD, BLD, BRU };

// Eingangsformat
enum class InputFormat {
    NTSF1_AFormat,   // 4 Kapseln (Reihenfolge ueber inputCapsule), mit Kapselkorrektur
    BFormat_FuMa,    // W X Y Z, W mit -3 dB (FuMa), keine Kapselkorrektur
    BFormat_AmbiX    // W Y Z X (ACN/SN3D), keine Kapselkorrektur
};

// Montage des Mikrofons
enum class Mount {
    Upright,    // stehend, Mikrofon zeigt nach oben
    Inverted,   // haengend (180 Grad um die X-Achse gedreht)
    EndFire     // waagerecht, Mikrofonspitze zeigt nach vorn
};

// Ausgangsformate, Kanalreihenfolge wie Pro Tools
enum class Layout {
    Mono,       // ein virtuelles Mikrofon nach vorn
    Stereo,     // L R
    L5_1,       // L C R Ls Rs LFE
    L7_1,       // L C R Lss Rss Lsr Rsr LFE
    L5_1_4,     // L C R Ls Rs LFE Ltf Rtf Ltr Rtr
    L7_1_4,     // L C R Lss Rss Lsr Rsr LFE Ltf Rtf Ltr Rtr
    AmbiX_FOA   // W Y Z X (ACN/SN3D), fuer externen Decoder
};

struct Params {
    double sampleRate      = 48000.0;

    InputFormat input      = InputFormat::NTSF1_AFormat;

    // Welche Kapsel liegt auf welchem Eingang (NT-SF1-Doku pruefen!)
    Capsule inputCapsule[SF_NUM_IN] = { Capsule::FLU, Capsule::FRD,
                                        Capsule::BLD, Capsule::BRU };

    Mount  mount           = Mount::Upright;
    double yawDeg          = 0.0;   // positiv = Schallfeld nach links drehen
    double pitchDeg        = 0.0;   // positiv = Vorderseite nach oben
    double rollDeg         = 0.0;   // positiv = linke Seite nach oben

    // Virtuelle Mikrofone: 0 = Kugel, 0.5 = Niere, 1 = Acht
    double pattern         = 0.5;
    // Pattern-Trim pro Ausgangskanal (Index = Kanal im Stem), wird auf pattern addiert
    double patternTrim[SF_MAX_OUT] = {};
    // Pegel pro Ausgangskanal in dB (LFE separat ueber lfeGainDb)
    double channelGainDb[SF_MAX_OUT] = {};
    double stereoAngleDeg  = 45.0;  // halber Oeffnungswinkel der Stereo-Mikrofone

    Layout layout          = Layout::L7_1_4;
    double outGainDb       = 0.0;
    bool   normalizeDiffuse = true;  // Lautheit bei Pattern-Wechsel konstant halten
    double lfeGainDb       = -120.0; // <= -120 = LFE stumm
    double lfeCutoffHz     = 120.0;

    // Kapselkorrektur als High-Shelf (Startwerte, per Vergleich mit RØDE abgleichen)
    double wShelfHz        = 5000.0;
    double wShelfDb        = 0.0;
    double xyzShelfHz      = 5000.0;
    double xyzShelfDb      = 0.0;

    // Glaettung von Parameteraenderungen
    double smoothMs        = 20.0;
};

// Anzahl dekodierter Ausgaenge eines Layouts
int numOutputs(Layout l);

// Ausgangsbreite des Plugins (= numOutputs)
int trackChannels(Layout l);

// Index des LFE-Kanals oder -1
int lfeIndex(Layout l);

// Name des Lautsprechers auf Kanal idx (z. B. "Lss"), "LFE" fuer den LFE-Kanal,
// fuer AmbiX "W", "Y", "Z", "X"
const char* channelName(Layout l, int idx);

// Berechnet den kompletten Koeffizienten-Block
void computeCoeffs(const Params& p, SFCoeffs* out);

} // namespace sf
