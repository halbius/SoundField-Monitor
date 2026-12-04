// sftest - Offline-Test fuer SFCore
//
//   sftest selftest
//   sftest render <in_aformat.wav> <out.wav> [Optionen]
//
// Optionen:
//   --layout mono|st|51|71|514|714|ambix (Standard 714)
//   --pattern <0..1>               (0 Kugel, 0.5 Niere, 1 Acht; Standard 0.5)
//   --mount upright|inverted|endfire
//   --yaw <deg> --pitch <deg> --roll <deg>
//   --input afmt|fuma|ambix        (Standard afmt = NT-SF1 A-Format)
//   --order FLU,FRD,BLD,BRU        (Kapsel je Eingang 1..4)
//   --wshelf <Hz>:<dB>  --xyzshelf <Hz>:<dB>
//   --gain <dB>  --lfe <dB>
//   --block <n>                    (Blockgroesse, Standard 4 wie auf HDX)

#include "SFCoeffs.h"
#include "SFCore.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace sf;

// ---------------------------------------------------------------- WAV I/O

struct Wav {
    int channels = 0;
    int sampleRate = 0;
    std::vector<std::vector<float>> data; // [kanal][sample]
};

static uint32_t rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24); }
static uint16_t rd16(const unsigned char* p) { return uint16_t(p[0] | (p[1] << 8)); }

static bool readWav(const char* path, Wav& w)
{
    FILE* f = std::fopen(path, "rb");
    if (!f) { std::fprintf(stderr, "Kann %s nicht oeffnen\n", path); return false; }
    std::vector<unsigned char> buf;
    unsigned char tmp[65536]; size_t n;
    while ((n = std::fread(tmp, 1, sizeof tmp, f)) > 0) buf.insert(buf.end(), tmp, tmp + n);
    std::fclose(f);

    if (buf.size() < 12 || std::memcmp(&buf[0], "RIFF", 4) || std::memcmp(&buf[8], "WAVE", 4)) {
        std::fprintf(stderr, "Keine WAV-Datei\n"); return false;
    }
    int fmt = 0, bits = 0; size_t pos = 12;
    const unsigned char* pcm = nullptr; size_t pcmBytes = 0;
    while (pos + 8 <= buf.size()) {
        const uint32_t sz = rd32(&buf[pos + 4]);
        const unsigned char* body = &buf[pos + 8];
        if (!std::memcmp(&buf[pos], "fmt ", 4)) {
            fmt = rd16(body); w.channels = rd16(body + 2); w.sampleRate = int(rd32(body + 4));
            bits = rd16(body + 14);
            if (fmt == 0xFFFE && sz >= 40) fmt = rd16(body + 24); // Extensible: Subformat
        } else if (!std::memcmp(&buf[pos], "data", 4)) {
            pcm = body; pcmBytes = std::min<size_t>(sz, buf.size() - pos - 8);
        }
        pos += 8 + sz + (sz & 1);
    }
    if (!pcm || w.channels <= 0) { std::fprintf(stderr, "fmt/data fehlt\n"); return false; }
    if (!((fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) {
        std::fprintf(stderr, "Format nicht unterstuetzt (fmt %d, %d bit)\n", fmt, bits); return false;
    }
    const int bps = bits / 8;
    const size_t frames = pcmBytes / (size_t(bps) * w.channels);
    w.data.assign(w.channels, std::vector<float>(frames));
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < w.channels; ++c) {
            const unsigned char* p = pcm + (i * w.channels + c) * bps;
            float v;
            if (fmt == 3) { uint32_t u = rd32(p); std::memcpy(&v, &u, 4); }
            else if (bits == 16) v = int16_t(rd16(p)) / 32768.0f;
            else if (bits == 24) { int32_t s = (p[0] << 8) | (p[1] << 16) | (p[2] << 24); v = (s >> 8) / 8388608.0f; }
            else v = int32_t(rd32(p)) / 2147483648.0f;
            w.data[c][i] = v;
        }
    return true;
}

static void wr32(FILE* f, uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; std::fwrite(b, 1, 4, f); }
static void wr16(FILE* f, uint16_t v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) }; std::fwrite(b, 1, 2, f); }

static bool writeWav(const char* path, const Wav& w)
{
    FILE* f = std::fopen(path, "wb");
    if (!f) { std::fprintf(stderr, "Kann %s nicht schreiben\n", path); return false; }
    const size_t frames = w.data.empty() ? 0 : w.data[0].size();
    const uint32_t dataBytes = uint32_t(frames * w.channels * 4);
    std::fwrite("RIFF", 1, 4, f); wr32(f, 36 + dataBytes); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); wr32(f, 16); wr16(f, 3); wr16(f, uint16_t(w.channels));
    wr32(f, uint32_t(w.sampleRate)); wr32(f, uint32_t(w.sampleRate * w.channels * 4));
    wr16(f, uint16_t(w.channels * 4)); wr16(f, 32);
    std::fwrite("data", 1, 4, f); wr32(f, dataBytes);
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < w.channels; ++c) {
            uint32_t u; std::memcpy(&u, &w.data[c][i], 4); wr32(f, u);
        }
    std::fclose(f);
    return true;
}

// ------------------------------------------------------------ Verarbeitung

// Verarbeitet in Bloecken fester Groesse, wie der Host es tun wuerde
static void runBlocks(const SFCoeffs& c, const std::vector<std::vector<float>>& in,
                      std::vector<std::vector<float>>& out, int block)
{
    const size_t frames = in[0].size();
    out.assign(c.numCh, std::vector<float>(frames, 1.0f)); // 1.0: prueft, dass ungenutzte Kanaele stumm werden
    SFState st; SFCore_Reset(&st);
    for (size_t pos = 0; pos < frames; pos += block) {
        const int n = int(std::min<size_t>(block, frames - pos));
        const float* ip[SF_NUM_IN]; float* op[SF_MAX_OUT];
        for (int i = 0; i < SF_NUM_IN; ++i) ip[i] = in[i].data() + pos;
        for (int o = 0; o < c.numCh; ++o) op[o] = out[o].data() + pos;
        SFCore_Process(&c, &st, ip, op, n);
    }
}

// --------------------------------------------------------------- Selbsttest

static const double kPi = 3.14159265358979323846;

// Ideale Nierenkapseln, ebene Welle aus (az, el), Sinus 1 kHz
static std::vector<std::vector<float>> synthAFormat(double azDeg, double elDeg, int frames, double fs)
{
    const double el35 = std::asin(1.0 / std::sqrt(3.0));
    const double capAz[4] = { 45, -45, 135, -135 };
    const double capEl[4] = { el35, -el35, -el35, el35 };
    const double az = azDeg * kPi / 180.0, el = elDeg * kPi / 180.0;
    const double d[3] = { std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el) };
    std::vector<std::vector<float>> a(4, std::vector<float>(frames));
    for (int k = 0; k < 4; ++k) {
        const double ca = capAz[k] * kPi / 180.0;
        const double u[3] = { std::cos(capEl[k]) * std::cos(ca), std::cos(capEl[k]) * std::sin(ca), std::sin(capEl[k]) };
        const double gain = 0.5 + 0.5 * (u[0] * d[0] + u[1] * d[1] + u[2] * d[2]);
        for (int i = 0; i < frames; ++i)
            a[k][i] = float(gain * std::sin(2.0 * kPi * 1000.0 * i / fs));
    }
    return a;
}

static double rms(const std::vector<float>& v, size_t from)
{
    double s = 0; for (size_t i = from; i < v.size(); ++i) s += double(v[i]) * v[i];
    return std::sqrt(s / double(v.size() - from));
}

static int g_fail = 0;
static void check(bool ok, const char* what)
{
    std::printf("  [%s] %s\n", ok ? " OK " : "FAIL", what);
    if (!ok) ++g_fail;
}

static int loudestSpeaker(const Params& p, double az, double el)
{
    SFCoeffs c; computeCoeffs(p, &c);
    auto a = synthAFormat(az, el, 4800, p.sampleRate);
    std::vector<std::vector<float>> out; runBlocks(c, a, out, 4);
    int best = -1; double bestV = -1;
    for (int o = 0; o < c.numOut; ++o) {
        if (o == c.lfeIndex) continue;
        const double v = rms(out[o], 480);
        if (v > bestV) { bestV = v; best = o; }
    }
    return best;
}

static int selftest()
{
    const char* names714[] = { "L","C","R","Lss","Rss","Lsr","Rsr","LFE","Ltf","Rtf","Ltr","Rtr" };
    Params p; p.layout = Layout::L7_1_4; p.pattern = 0.9;

    std::printf("1) Richtung -> lautester Lautsprecher (7.1.4, Pattern 0.9)\n");
    struct { double az, el; int expect; } dirs[] = {
        {30,0,0},{0,0,1},{-30,0,2},{90,0,3},{-90,0,4},{135,0,5},{-135,0,6},
        {45,45,8},{-45,45,9},{135,45,10},{-135,45,11}
    };
    for (auto& d : dirs) {
        const int got = loudestSpeaker(p, d.az, d.el);
        char msg[128];
        std::snprintf(msg, sizeof msg, "az %5.0f el %3.0f -> %s (erwartet %s)", d.az, d.el,
                      got >= 0 ? names714[got] : "?", names714[d.expect]);
        check(got == d.expect, msg);
    }

    std::printf("2) Rotation\n");
    { Params q = p; q.yawDeg = 90; check(loudestSpeaker(q, 0, 0) == 3, "Yaw +90: Quelle vorn erscheint auf Lss"); }
    { Params q = p; q.mount = Mount::Inverted;
      // Haengendes Mikro: Links/Rechts und Oben/Unten sind im Mic-System vertauscht
      check(loudestSpeaker(q, 0, 0) == 1, "Inverted: Quelle vorn bleibt vorn (C)");
      check(loudestSpeaker(q, 90, 0) == 4, "Inverted: Quelle links (Mic-System) -> Rss"); }

    std::printf("3) AmbiX-Ausgang\n");
    {
        Params q; q.layout = Layout::AmbiX_FOA;
        SFCoeffs c; computeCoeffs(q, &c);
        const double az = 60, el = 20;
        auto a = synthAFormat(az, el, 4800, q.sampleRate);
        std::vector<std::vector<float>> out; runBlocks(c, a, out, 64);
        const double W = rms(out[0], 480), Y = rms(out[1], 480), Z = rms(out[2], 480), X = rms(out[3], 480);
        const double r = kPi / 180.0;
        const double ex = std::cos(el*r)*std::cos(az*r), ey = std::cos(el*r)*std::sin(az*r), ez = std::sin(el*r);
        char msg[160];
        std::snprintf(msg, sizeof msg, "W/X/Y/Z relativ: %.3f %.3f %.3f %.3f (erwartet 1 %.3f %.3f %.3f)",
                      1.0, X / W, Y / W, Z / W, ex, ey, ez);
        check(std::fabs(X / W - ex) < 1e-3 && std::fabs(Y / W - ey) < 1e-3 && std::fabs(Z / W - ez) < 1e-3, msg);
    }

    std::printf("4) Latenz: Impuls -> Ausgang ab Sample 0\n");
    {
        Params q = p; q.wShelfDb = 3; q.xyzShelfDb = 4;
        SFCoeffs c; computeCoeffs(q, &c);
        std::vector<std::vector<float>> a(4, std::vector<float>(64, 0.0f));
        a[0][0] = 1.0f;
        std::vector<std::vector<float>> out; runBlocks(c, a, out, 4);
        int firstNonZero = 1 << 30;
        for (int o = 0; o < c.numOut; ++o)
            for (int i = 0; i < 64; ++i) if (std::fabs(out[o][i]) > 1e-9f) { firstNonZero = std::min(firstNonZero, i); break; }
        check(firstNonZero == 0, "Erste Ausgabe in Sample 0 (keine Latenz)");
    }

    std::printf("5) Blockgroesse ohne Einfluss (4 vs. 1024)\n");
    {
        Params q = p; q.xyzShelfDb = 3;
        SFCoeffs c; computeCoeffs(q, &c);
        auto a = synthAFormat(77, 12, 9000, q.sampleRate);
        std::vector<std::vector<float>> o1, o2; runBlocks(c, a, o1, 4); runBlocks(c, a, o2, 1024);
        double maxd = 0;
        for (int o = 0; o < c.numOut; ++o)
            for (size_t i = 0; i < o1[o].size(); ++i) maxd = std::max(maxd, double(std::fabs(o1[o][i] - o2[o][i])));
        char msg[96]; std::snprintf(msg, sizeof msg, "max. Abweichung %.2e", maxd);
        check(maxd < 1e-6, msg);
    }

    std::printf("6) Diffusfeld-Normierung: Leistungssumme unabhaengig vom Pattern\n");
    {
        double ref = -1; bool ok = true;
        for (double pat : { 0.0, 0.5, 1.0 }) {
            Params q = p; q.pattern = pat;
            SFCoeffs c; computeCoeffs(q, &c);
            // Diffusfeld-Leistung = sum_o (w0^2 + (wx^2+wy^2+wz^2)/3)  fuer SN3D
            double pw = 0;
            for (int o = 0; o < c.numOut; ++o) {
                if (o == c.lfeIndex) continue;
                pw += c.dec[o][0] * c.dec[o][0]
                    + (c.dec[o][1] * c.dec[o][1] + c.dec[o][2] * c.dec[o][2] + c.dec[o][3] * c.dec[o][3]) / 3.0;
            }
            if (ref < 0) ref = pw; else ok = ok && std::fabs(pw - ref) < 1e-4;
            std::printf("     Pattern %.1f: Leistung %.4f\n", pat, pw);
        }
        check(ok, "konstant");
    }

    std::printf("7) Stereo und Mono (HOA-1st-Spur -> 2 bzw. 1 Kanal)\n");
    {
        Params q; q.layout = Layout::Stereo; q.pattern = 0.5;
        SFCoeffs c; computeCoeffs(q, &c);
        auto a = synthAFormat(60, 0, 4800, q.sampleRate);
        std::vector<std::vector<float>> out; runBlocks(c, a, out, 4);
        check(c.numCh == 2 && c.numOut == 2, "Stereo: 2 Ausgaenge");
        check(rms(out[0], 480) > 2.0 * rms(out[1], 480), "Stereo: Quelle links -> L deutlich lauter als R");

        Params m; m.layout = Layout::Mono; m.pattern = 0.5;
        computeCoeffs(m, &c);
        auto front = synthAFormat(0, 0, 4800, m.sampleRate), back = synthAFormat(180, 0, 4800, m.sampleRate);
        std::vector<std::vector<float>> of, ob; runBlocks(c, front, of, 4); runBlocks(c, back, ob, 4);
        check(c.numCh == 1, "Mono: 1 Ausgang");
        check(rms(ob[0], 480) < 0.01 * rms(of[0], 480), "Mono-Niere: hinten ausgeloescht");
    }

    std::printf("7b) Stereo In-Place: Ausgaenge 1-2 teilen Puffer mit Eingaengen 1-2\n");
    {
        Params q; q.layout = Layout::Stereo;
        SFCoeffs c; computeCoeffs(q, &c);
        const int N = 4800;
        auto a = synthAFormat(25, 10, N, q.sampleRate);
        std::vector<std::vector<float>> ref; runBlocks(c, a, ref, 4);
        auto buf = a;
        SFState st; SFCore_Reset(&st);
        for (int pos = 0; pos < N; pos += 4) {
            const float* ip[4]; float* op[2];
            for (int k = 0; k < 4; ++k) ip[k] = buf[k].data() + pos;
            op[0] = buf[0].data() + pos; op[1] = buf[1].data() + pos;
            SFCore_Process(&c, &st, ip, op, 4);
        }
        double maxd = 0;
        for (int o = 0; o < 2; ++o) for (int i = 0; i < N; ++i) maxd = std::max(maxd, double(std::fabs(buf[o][i] - ref[o][i])));
        char msg[96]; std::snprintf(msg, sizeof msg, "identisch zur Referenz (max. Abw. %.1e)", maxd);
        check(maxd < 1e-7, msg);
    }

    std::printf("8) 4 -> 12 Kanaele, Ausgaenge 1-4 teilen Puffer mit den Eingaengen\n");
    {
        Params q = p;
        SFCoeffs c; computeCoeffs(q, &c);
        const int N = 4800;
        auto a = synthAFormat(-30, 0, N, q.sampleRate);
        // Referenz mit getrennten Puffern
        std::vector<std::vector<float>> ref; runBlocks(c, a, ref, 4);
        // In-Place: 12 Puffer, die ersten 4 tragen das A-Format, Rest Muell
        std::vector<std::vector<float>> buf(12, std::vector<float>(N, 0.7f));
        for (int k = 0; k < 4; ++k) buf[k] = a[k];
        SFState st; SFCore_Reset(&st);
        for (int pos = 0; pos < N; pos += 4) {
            float* pp[12]; for (int o = 0; o < 12; ++o) pp[o] = buf[o].data() + pos;
            SFCore_Process(&c, &st, (const float* const*)pp, pp, 4);
        }
        double maxd = 0;
        for (int o = 0; o < 12; ++o) for (int i = 0; i < N; ++i) maxd = std::max(maxd, double(std::fabs(buf[o][i] - ref[o][i])));
        char msg[96]; std::snprintf(msg, sizeof msg, "In-Place identisch zur Referenz (max. Abw. %.1e)", maxd);
        check(maxd < 1e-7, msg);
    }

    std::printf("9) B-Format-Eingang (FuMa, AmbiX) -> AmbiX-Ausgang\n");
    {
        const double az = -70, el = 25, r = kPi / 180.0;
        const double ex = std::cos(el*r)*std::cos(az*r), ey = std::cos(el*r)*std::sin(az*r), ez = std::sin(el*r);
        const int N = 2400;
        std::vector<std::vector<float>> fuma(4, std::vector<float>(N)), ambix(4, std::vector<float>(N));
        for (int i = 0; i < N; ++i) {
            const float v = float(std::sin(2.0 * kPi * 1000.0 * i / 48000.0));
            fuma[0][i] = float(v / std::sqrt(2.0)); fuma[1][i] = float(v * ex); fuma[2][i] = float(v * ey); fuma[3][i] = float(v * ez);
            ambix[0][i] = v; ambix[1][i] = float(v * ey); ambix[2][i] = float(v * ez); ambix[3][i] = float(v * ex);
        }
        for (int k = 0; k < 2; ++k) {
            Params q; q.layout = Layout::AmbiX_FOA;
            q.input = k == 0 ? InputFormat::BFormat_FuMa : InputFormat::BFormat_AmbiX;
            q.xyzShelfDb = 6; // darf bei B-Format nicht wirken
            SFCoeffs c; computeCoeffs(q, &c);
            std::vector<std::vector<float>> out; runBlocks(c, k == 0 ? fuma : ambix, out, 4);
            double maxd = 0;
            for (int i = 0; i < N; ++i) for (int o = 0; o < 4; ++o)
                maxd = std::max(maxd, double(std::fabs(out[o][i] - ambix[o][i])));
            char msg[96]; std::snprintf(msg, sizeof msg, "%s: Ausgang = AmbiX-Referenz (max. Abw. %.1e)", k == 0 ? "FuMa" : "AmbiX", maxd);
            check(maxd < 1e-5, msg);
        }
    }

    std::printf("10) Pattern-Trim und Kanalpegel wirken nur auf ihren Kanal\n");
    {
        Params q; q.layout = Layout::L7_1_4;
        auto a = synthAFormat(20, 10, 4800, q.sampleRate);
        SFCoeffs c; computeCoeffs(q, &c);
        std::vector<std::vector<float>> ref; runBlocks(c, a, ref, 4);

        Params t = q; t.patternTrim[0] = 0.4;  // nur L schaerfer
        computeCoeffs(t, &c);
        std::vector<std::vector<float>> o1; runBlocks(c, a, o1, 4);
        bool othersSame = true;
        for (int o = 1; o < 12; ++o) othersSame = othersSame && std::fabs(rms(o1[o], 480) - rms(ref[o], 480)) < 1e-6;
        check(std::fabs(rms(o1[0], 480) - rms(ref[0], 480)) > 1e-3 && othersSame, "Trim auf L aendert nur L");

        Params g = q; g.channelGainDb[3] = -6.0206;  // Lss halbe Amplitude
        computeCoeffs(g, &c);
        std::vector<std::vector<float>> o2; runBlocks(c, a, o2, 4);
        check(std::fabs(rms(o2[3], 480) / rms(ref[3], 480) - 0.5) < 1e-4, "Lss -6 dB = halbe Amplitude");
    }

    std::printf("\n%s (%d Fehler)\n", g_fail ? "FEHLGESCHLAGEN" : "ALLE TESTS OK", g_fail);
    return g_fail ? 1 : 0;
}

// ----------------------------------------------------------------- render

static bool parseCapsule(const std::string& s, Capsule& c)
{
    if (s == "FLU") c = Capsule::FLU; else if (s == "FRD") c = Capsule::FRD;
    else if (s == "BLD") c = Capsule::BLD; else if (s == "BRU") c = Capsule::BRU;
    else return false;
    return true;
}

static int render(int argc, char** argv)
{
    if (argc < 4) { std::fprintf(stderr, "render <in.wav> <out.wav> [Optionen]\n"); return 2; }
    Wav in;
    if (!readWav(argv[2], in)) return 1;
    if (in.channels != 4) { std::fprintf(stderr, "Erwarte 4-Kanal-A-Format, Datei hat %d Kanaele\n", in.channels); return 1; }

    Params p; p.sampleRate = in.sampleRate;
    int block = 4;
    for (int i = 4; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) { std::fprintf(stderr, "Wert fehlt fuer %s\n", a.c_str()); std::exit(2); } return argv[++i]; };
        if (a == "--layout") {
            std::string v = next();
            if (v == "mono") p.layout = Layout::Mono; else if (v == "st") p.layout = Layout::Stereo; else if (v == "51") p.layout = Layout::L5_1; else if (v == "71") p.layout = Layout::L7_1;
            else if (v == "514") p.layout = Layout::L5_1_4; else if (v == "714") p.layout = Layout::L7_1_4;
            else if (v == "ambix") p.layout = Layout::AmbiX_FOA;
            else { std::fprintf(stderr, "Unbekanntes Layout\n"); return 2; }
        }
        else if (a == "--input") {
            std::string v = next();
            if (v == "afmt") p.input = InputFormat::NTSF1_AFormat;
            else if (v == "fuma") p.input = InputFormat::BFormat_FuMa;
            else if (v == "ambix") p.input = InputFormat::BFormat_AmbiX;
            else { std::fprintf(stderr, "Unbekanntes Eingangsformat\n"); return 2; }
        }
        else if (a == "--pattern") p.pattern = std::atof(next().c_str());
        else if (a == "--yaw") p.yawDeg = std::atof(next().c_str());
        else if (a == "--pitch") p.pitchDeg = std::atof(next().c_str());
        else if (a == "--roll") p.rollDeg = std::atof(next().c_str());
        else if (a == "--gain") p.outGainDb = std::atof(next().c_str());
        else if (a == "--lfe") p.lfeGainDb = std::atof(next().c_str());
        else if (a == "--block") block = std::max(1, std::atoi(next().c_str()));
        else if (a == "--mount") {
            std::string v = next();
            if (v == "upright") p.mount = Mount::Upright; else if (v == "inverted") p.mount = Mount::Inverted;
            else if (v == "endfire") p.mount = Mount::EndFire; else { std::fprintf(stderr, "Unbekannte Montage\n"); return 2; }
        }
        else if (a == "--order") {
            std::string v = next(); size_t s = 0;
            for (int k = 0; k < 4; ++k) {
                size_t e = v.find(',', s);
                if (!parseCapsule(v.substr(s, e == std::string::npos ? std::string::npos : e - s), p.inputCapsule[k])) {
                    std::fprintf(stderr, "Ungueltige Kapselreihenfolge\n"); return 2;
                }
                s = e + 1;
            }
        }
        else if (a == "--wshelf" || a == "--xyzshelf") {
            std::string v = next(); double hz = 0, db = 0;
            if (std::sscanf(v.c_str(), "%lf:%lf", &hz, &db) != 2) { std::fprintf(stderr, "Format <Hz>:<dB>\n"); return 2; }
            if (a == "--wshelf") { p.wShelfHz = hz; p.wShelfDb = db; } else { p.xyzShelfHz = hz; p.xyzShelfDb = db; }
        }
        else { std::fprintf(stderr, "Unbekannte Option %s\n", a.c_str()); return 2; }
    }

    SFCoeffs c; computeCoeffs(p, &c);
    Wav out; out.channels = c.numCh; out.sampleRate = in.sampleRate;
    runBlocks(c, in.data, out.data, block);
    if (!writeWav(argv[3], out)) return 1;
    std::printf("%s: %zu Samples, 4 -> %d Kanaele\n", argv[3], in.data[0].size(), c.numCh);
    return 0;
}

int main(int argc, char** argv)
{
    if (argc >= 2 && !std::strcmp(argv[1], "selftest")) return selftest();
    if (argc >= 2 && !std::strcmp(argv[1], "render")) return render(argc, argv);
    std::fprintf(stderr, "Aufruf: sftest selftest | sftest render <in.wav> <out.wav> [Optionen]\n");
    return 2;
}
