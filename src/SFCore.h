/*
 * SFCore - latenzfreier A-Format -> Lautsprecher-Decoder (1. Ordnung)
 *
 * Reines C, ohne dynamischen Speicher, ohne Bibliotheksaufrufe in der
 * Sample-Schleife. Laeuft unveraendert nativ und auf HDX (TI C672x).
 *
 * Signalfluss pro Sample:
 *   A[4] --(4x4 A2B)--> B[4] --(Biquads pro B-Kanal)--> B'[4]
 *        --(NxOut x 4 Decoder inkl. Rotation/Pattern/Gain)--> Out[N]
 *   optional: LFE-Ausgang zusaetzlich durch Tiefpass-Biquad
 *
 * Alle Koeffizienten werden auf dem Host berechnet (SFCoeffs.cpp).
 * Auf dem DSP wird nur multipliziert, addiert und gefiltert.
 */
#ifndef SFCORE_H
#define SFCORE_H

#ifdef __cplusplus
extern "C" {
#endif

#define SF_NUM_IN        4
#define SF_MAX_OUT       12
#define SF_NUM_B         4   /* W, X, Y, Z (intern SN3D, W = 1 fuer ebene Welle) */
#define SF_BIQ_PER_B     2   /* zwei Biquads pro B-Kanal */

typedef struct {
    float b0, b1, b2, a1, a2;   /* a0 = 1 normiert */
} SFBiquad;

/* Koeffizienten-Block: wird vom Host geschrieben, vom Algorithmus nur gelesen.
 * Feste Groesse, POD, damit er 1:1 als AAX-Paket uebertragen werden kann. */
typedef struct {
    float    a2b[SF_NUM_B][SF_NUM_IN];        /* B = a2b * A                        */
    SFBiquad bq[SF_NUM_B][SF_BIQ_PER_B];      /* Kapselkorrektur pro B-Kanal         */
    float    dec[SF_MAX_OUT][SF_NUM_B];       /* Out = dec * B' (Ziel fuer Smoothing) */
    SFBiquad lfeLP;                           /* nur auf Ausgang lfeIndex            */
    int      numOut;                          /* dekodierte Ausgaenge 1..SF_MAX_OUT   */
    int      numCh;                           /* Ausgangsbreite (>= numOut); Rest stumm  */
    int      lfeIndex;                        /* -1 = kein LFE                        */
    float    smoothCoef;                      /* One-Pole pro Sample, 0 < k <= 1      */
} SFCoeffs;

/* Zustand pro Instanz */
typedef struct {
    float z[SF_NUM_B][SF_BIQ_PER_B][2];       /* DF2T-Zustaende                       */
    float lfeZ[2];
    float dec[SF_MAX_OUT][SF_NUM_B];          /* aktuell (geglaettet)                 */
    int   initialized;
} SFState;

/* Groessen-Check: Host und TI muessen exakt dasselbe Layout sehen.
 * Alle Member sind 4 Byte gross, daher ist das Layout unabhaengig vom Packing. */
typedef char SFCoeffs_size_check[(sizeof(SFCoeffs) == 113 * 4) ? 1 : -1];
typedef char SFState_size_check [(sizeof(SFState)  ==  67 * 4) ? 1 : -1];

void SFCore_Reset(SFState* s);

/*
 * in:  4 Eingangspuffer (A-Format von der HOA-1st-Spur)
 * out: c->numCh Ausgangspuffer (Pro-Tools-Stem-Reihenfolge).
 *      Kanaele numOut..numCh-1 werden stumm geschaltet.
 * n:   Anzahl Samples
 * In-Place (in == out) ist erlaubt.
 */
void SFCore_Process(const SFCoeffs* c, SFState* s,
                    const float* const* in, float* const* out, int n);

#ifdef __cplusplus
}
#endif

#endif /* SFCORE_H */
