#include "SFCoeffs.h"

#include <cmath>
#include <cstring>
#include <utility>

namespace sf {

namespace {

constexpr double kPi = 3.14159265358979323846;
inline double deg2rad(double d) { return d * kPi / 180.0; }

struct Vec3 { double x, y, z; };
struct Mat3 { double m[3][3]; };

Vec3 dirFromAzEl(double azDeg, double elDeg)
{
    // X vorn, Y links, Z oben; Azimut positiv nach links
    const double az = deg2rad(azDeg), el = deg2rad(elDeg);
    return { std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el) };
}

Mat3 identity() { return {{{1,0,0},{0,1,0},{0,0,1}}}; }

Mat3 mul(const Mat3& a, const Mat3& b)
{
    Mat3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                r.m[i][j] += a.m[i][k] * b.m[k][j];
    return r;
}

Mat3 rotX(double a) { const double c = std::cos(a), s = std::sin(a); return {{{1,0,0},{0,c,-s},{0,s,c}}}; }
Mat3 rotY(double a) { const double c = std::cos(a), s = std::sin(a); return {{{c,0,s},{0,1,0},{-s,0,c}}}; }
Mat3 rotZ(double a) { const double c = std::cos(a), s = std::sin(a); return {{{c,-s,0},{s,c,0},{0,0,1}}}; }

// Rotation vom Mikrofon- ins Abhoer-Koordinatensystem: B_welt = R * B_mic
Mat3 fieldRotation(const Params& p)
{
    Mat3 mount = identity();
    switch (p.mount) {
        case Mount::Upright:  break;
        case Mount::Inverted: mount = rotX(kPi); break;           // Kopf nach unten
        case Mount::EndFire:  mount = rotY(kPi / 2.0); break;     // Mikrofon-Z zeigt nach vorn
    }
    // Yaw um Z, Pitch: Vorderseite hoch (= negative Drehung um Y), Roll um X
    const Mat3 user = mul(rotZ(deg2rad(p.yawDeg)),
                      mul(rotY(-deg2rad(p.pitchDeg)), rotX(deg2rad(p.rollDeg))));
    return mul(user, mount);
}

Vec3 capsuleDir(Capsule c)
{
    const double el = std::asin(1.0 / std::sqrt(3.0)) * 180.0 / kPi; // 35.26 Grad
    switch (c) {
        case Capsule::FLU: return dirFromAzEl(  45.0,  el);
        case Capsule::FRD: return dirFromAzEl( -45.0, -el);
        case Capsule::BLD: return dirFromAzEl( 135.0, -el);
        case Capsule::BRU: return dirFromAzEl(-135.0,  el);
    }
    return {1, 0, 0};
}

// 4x4-Inversion (Gauss-Jordan mit Pivotsuche)
bool invert4(const double in[4][4], double out[4][4])
{
    double a[4][8];
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 8; ++j)
            a[i][j] = (j < 4) ? in[i][j] : (j - 4 == i ? 1.0 : 0.0);

    for (int col = 0; col < 4; ++col) {
        int piv = col;
        for (int r = col + 1; r < 4; ++r)
            if (std::fabs(a[r][col]) > std::fabs(a[piv][col])) piv = r;
        if (std::fabs(a[piv][col]) < 1e-12) return false;
        if (piv != col)
            for (int j = 0; j < 8; ++j) { const double t = a[piv][j]; a[piv][j] = a[col][j]; a[col][j] = t; }
        const double d = a[col][col];
        for (int j = 0; j < 8; ++j) a[col][j] /= d;
        for (int r = 0; r < 4; ++r) {
            if (r == col) continue;
            const double f = a[r][col];
            for (int j = 0; j < 8; ++j) a[r][j] -= f * a[col][j];
        }
    }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) out[i][j] = a[i][j + 4];
    return true;
}

SFBiquad biquadIdentity() { return { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f }; }

SFBiquad normalize(double b0, double b1, double b2, double a0, double a1, double a2)
{
    return { float(b0 / a0), float(b1 / a0), float(b2 / a0), float(a1 / a0), float(a2 / a0) };
}

// RBJ High-Shelf, Steigung S = 1
SFBiquad highShelf(double fs, double f, double gainDb)
{
    if (std::fabs(gainDb) < 1e-3) return biquadIdentity();
    f = std::fmin(f, 0.45 * fs);
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w0 = 2.0 * kPi * f / fs;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);
    const double sA = 2.0 * std::sqrt(A) * alpha;
    return normalize(A * ((A + 1) + (A - 1) * cw + sA),
                     -2.0 * A * ((A - 1) + (A + 1) * cw),
                     A * ((A + 1) + (A - 1) * cw - sA),
                     (A + 1) - (A - 1) * cw + sA,
                     2.0 * ((A - 1) - (A + 1) * cw),
                     (A + 1) - (A - 1) * cw - sA);
}

// RBJ Tiefpass, Q = 0.7071
SFBiquad lowPass(double fs, double f)
{
    f = std::fmin(f, 0.45 * fs);
    const double w0 = 2.0 * kPi * f / fs;
    const double cw = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * 0.70710678118654752);
    return normalize((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
}

struct Speaker { double az, el; bool lfe; const char* name; };

int speakers(Layout l, double stereoAngle, Speaker* out)
{
    if (l == Layout::Mono) {
        out[0] = { 0, 0, false, "C" };
        return 1;
    }
    if (l == Layout::Stereo) {
        out[0] = { stereoAngle, 0, false, "L" };
        out[1] = { -stereoAngle, 0, false, "R" };
        return 2;
    }
    // Winkel nach Dolby/ITU, Reihenfolge wie Pro-Tools-Stem
    static const Speaker k51[]  = {{30,0,false,"L"},{0,0,false,"C"},{-30,0,false,"R"},{110,0,false,"Ls"},{-110,0,false,"Rs"},{0,0,true,"LFE"}};
    static const Speaker k71[]  = {{30,0,false,"L"},{0,0,false,"C"},{-30,0,false,"R"},{90,0,false,"Lss"},{-90,0,false,"Rss"},
                                   {135,0,false,"Lsr"},{-135,0,false,"Rsr"},{0,0,true,"LFE"}};
    static const Speaker k514[] = {{30,0,false,"L"},{0,0,false,"C"},{-30,0,false,"R"},{110,0,false,"Ls"},{-110,0,false,"Rs"},{0,0,true,"LFE"},
                                   {45,45,false,"Ltf"},{-45,45,false,"Rtf"},{135,45,false,"Ltr"},{-135,45,false,"Rtr"}};
    static const Speaker k714[] = {{30,0,false,"L"},{0,0,false,"C"},{-30,0,false,"R"},{90,0,false,"Lss"},{-90,0,false,"Rss"},
                                   {135,0,false,"Lsr"},{-135,0,false,"Rsr"},{0,0,true,"LFE"},
                                   {45,45,false,"Ltf"},{-45,45,false,"Rtf"},{135,45,false,"Ltr"},{-135,45,false,"Rtr"}};
    const Speaker* src = nullptr; int n = 0;
    switch (l) {
        case Layout::L5_1:   src = k51;  n = 6;  break;
        case Layout::L7_1:   src = k71;  n = 8;  break;
        case Layout::L5_1_4: src = k514; n = 10; break;
        case Layout::L7_1_4: src = k714; n = 12; break;
        default: return 0;
    }
    for (int i = 0; i < n; ++i) out[i] = src[i];
    return n;
}

} // namespace

int numOutputs(Layout l)
{
    switch (l) {
        case Layout::Mono:      return 1;
        case Layout::Stereo:    return 2;
        case Layout::L5_1:      return 6;
        case Layout::L7_1:      return 8;
        case Layout::L5_1_4:    return 10;
        case Layout::L7_1_4:    return 12;
        case Layout::AmbiX_FOA: return 4;
    }
    return 0;
}

int trackChannels(Layout l)
{
    return numOutputs(l);
}

const char* channelName(Layout l, int idx)
{
    static const char* kAmbiX[4] = { "W", "Y", "Z", "X" };
    if (l == Layout::AmbiX_FOA)
        return (idx >= 0 && idx < 4) ? kAmbiX[idx] : "";
    Speaker spk[SF_MAX_OUT];
    const int n = speakers(l, 45.0, spk);
    return (idx >= 0 && idx < n) ? spk[idx].name : "";
}

int lfeIndex(Layout l)
{
    switch (l) {
        case Layout::L5_1:   return 5;
        case Layout::L7_1:   return 7;
        case Layout::L5_1_4: return 5;
        case Layout::L7_1_4: return 7;
        case Layout::AmbiX_FOA: return -1;
        case Layout::Stereo:    return -1;
        case Layout::Mono:      return -1;
    }
    return -1;
}

void computeCoeffs(const Params& p, SFCoeffs* c)
{
    std::memset(c, 0, sizeof(SFCoeffs));
    const double fs = p.sampleRate;

    // --- Eingang -> B (intern W X Y Z, SN3D: W = 1, |XYZ| = 1 fuer ebene Welle) ---
    if (p.input == InputFormat::NTSF1_AFormat) {
        // Ideale Nierenkapsel: a_i = 0.5*W + 0.5*(u_i . [X Y Z])  =>  B = M^-1 * A
        double M[4][4], Minv[4][4];
        for (int i = 0; i < SF_NUM_IN; ++i) {
            const Vec3 u = capsuleDir(p.inputCapsule[i]);
            M[i][0] = 0.5; M[i][1] = 0.5 * u.x; M[i][2] = 0.5 * u.y; M[i][3] = 0.5 * u.z;
        }
        if (!invert4(M, Minv)) {
            // Ungueltige Kapselzuordnung (z. B. doppelt): stumm schalten
            c->numOut = numOutputs(p.layout);
            c->numCh = trackChannels(p.layout);
            c->lfeIndex = -1;
            c->smoothCoef = 1.0f;
            for (int b = 0; b < SF_NUM_B; ++b)
                for (int k = 0; k < SF_BIQ_PER_B; ++k) c->bq[b][k] = biquadIdentity();
            c->lfeLP = biquadIdentity();
            return;
        }
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 4; ++i) c->a2b[b][i] = float(Minv[b][i]);
    } else if (p.input == InputFormat::BFormat_FuMa) {
        // FuMa 1. Ordnung: W X Y Z, W um 1/sqrt(2) abgesenkt
        c->a2b[0][0] = float(std::sqrt(2.0));
        c->a2b[1][1] = 1.0f;
        c->a2b[2][2] = 1.0f;
        c->a2b[3][3] = 1.0f;
    } else {
        // AmbiX: W Y Z X (ACN/SN3D)
        c->a2b[0][0] = 1.0f;   // W <- in 1
        c->a2b[1][3] = 1.0f;   // X <- in 4
        c->a2b[2][1] = 1.0f;   // Y <- in 2
        c->a2b[3][2] = 1.0f;   // Z <- in 3
    }

    // --- Kapselkorrektur (nur A-Format) ------------------------------------
    // Biquad 0: Shelf. Biquad 1: reserviert fuer NT-SF1-Kalibrierung.
    const bool aFormat = (p.input == InputFormat::NTSF1_AFormat);
    c->bq[0][0] = aFormat ? highShelf(fs, p.wShelfHz, p.wShelfDb) : biquadIdentity();
    c->bq[0][1] = biquadIdentity();
    for (int b = 1; b < 4; ++b) {
        c->bq[b][0] = aFormat ? highShelf(fs, p.xyzShelfHz, p.xyzShelfDb) : biquadIdentity();
        c->bq[b][1] = biquadIdentity();
    }

    // --- Decoder ---------------------------------------------------------
    const Mat3 R = fieldRotation(p);
    const double outGain = std::pow(10.0, p.outGainDb / 20.0);
    c->numOut = numOutputs(p.layout);
    c->numCh = trackChannels(p.layout);
    c->lfeIndex = lfeIndex(p.layout);
    c->lfeLP = lowPass(fs, p.lfeCutoffHz);

    if (p.layout == Layout::AmbiX_FOA) {
        // ACN-Reihenfolge W Y Z X, SN3D, mit Rotation
        c->dec[0][0] = float(outGain);
        const int acnRow[3] = { 1, 2, 0 }; // Y, Z, X -> Zeile von R
        for (int o = 1; o < 4; ++o)
            for (int j = 0; j < 3; ++j)
                c->dec[o][1 + j] = float(outGain * R.m[acnRow[o - 1]][j]);
    } else {
        Speaker spk[SF_MAX_OUT];
        const int n = speakers(p.layout, p.stereoAngleDeg, spk);
        int numMain = 0;
        for (int s = 0; s < n; ++s) if (!spk[s].lfe) ++numMain;

        const double lfeGain = (p.lfeGainDb <= -120.0) ? 0.0 : std::pow(10.0, p.lfeGainDb / 20.0);

        for (int s = 0; s < n; ++s) {
            if (spk[s].lfe) {
                c->dec[s][0] = float(lfeGain);
                continue;
            }
            // Pattern pro Kanal: Hauptwert + Trim, begrenzt auf Kugel..Acht
            const double pat = std::fmin(std::fmax(p.pattern + p.patternTrim[s], 0.0), 1.0);
            double g = outGain * std::pow(10.0, p.channelGainDb[s] / 20.0);
            if (p.normalizeDiffuse) {
                // Mittlere Leistung eines Musters (1-p) + p*cos ueber die Kugel: (1-p)^2 + p^2/3.
                // Pro Kanal normiert: Pattern-Aenderung aendert die Lautheit des Kanals nicht.
                const double perSpk = (1.0 - pat) * (1.0 - pat) + pat * pat / 3.0;
                g /= std::sqrt(numMain * perSpk);
            }
            const Vec3 d = dirFromAzEl(spk[s].az, spk[s].el);
            // Zeile = d^T * R  (Rotation in den Decoder eingerechnet)
            const double dr[3] = {
                d.x * R.m[0][0] + d.y * R.m[1][0] + d.z * R.m[2][0],
                d.x * R.m[0][1] + d.y * R.m[1][1] + d.z * R.m[2][1],
                d.x * R.m[0][2] + d.y * R.m[1][2] + d.z * R.m[2][2],
            };
            c->dec[s][0] = float(g * (1.0 - pat));
            for (int j = 0; j < 3; ++j) c->dec[s][1 + j] = float(g * pat * dr[j]);
        }
    }

    // --- Glaettung -------------------------------------------------------
    const double tauSamples = std::fmax(p.smoothMs, 0.01) * 0.001 * fs;
    c->smoothCoef = float(1.0 - std::exp(-1.0 / tauSamples));
}

} // namespace sf
