#include "SFCore.h"

/* C89-kompatibel gehalten (Deklarationen am Blockanfang) fuer den TI-Compiler. */

#define SF_SNAP_EPS 1.0e-6f

void SFCore_Reset(SFState* s)
{
    int b, k, o;
    for (b = 0; b < SF_NUM_B; ++b)
        for (k = 0; k < SF_BIQ_PER_B; ++k) {
            s->z[b][k][0] = 0.0f;
            s->z[b][k][1] = 0.0f;
        }
    s->lfeZ[0] = 0.0f;
    s->lfeZ[1] = 0.0f;
    for (o = 0; o < SF_MAX_OUT; ++o)
        for (b = 0; b < SF_NUM_B; ++b)
            s->dec[o][b] = 0.0f;
    s->initialized = 0;
}

/* Prueft, ob die Decoder-Matrix noch geglaettet werden muss.
 * Wenn alle Abweichungen winzig sind, wird auf das Ziel gesetzt. */
static int sf_needs_smoothing(const SFCoeffs* c, SFState* s)
{
    int o, b;
    float d;
    for (o = 0; o < c->numOut; ++o)
        for (b = 0; b < SF_NUM_B; ++b) {
            d = c->dec[o][b] - s->dec[o][b];
            if (d > SF_SNAP_EPS || d < -SF_SNAP_EPS)
                return 1;
        }
    return 0;
}

static float sf_biquad(const SFBiquad* q, float* z, float x)
{
    float y = q->b0 * x + z[0];
    z[0] = q->b1 * x - q->a1 * y + z[1];
    z[1] = q->b2 * x - q->a2 * y;
    return y;
}

void SFCore_Process(const SFCoeffs* c, SFState* s,
                    const float* const* in, float* const* out, int n)
{
    int i, b, k, o, smooth;
    int numOut = c->numOut;
    int numCh  = c->numCh;
    int lfe    = c->lfeIndex;
    float a[SF_NUM_IN];
    float B[SF_NUM_B];
    float y[SF_MAX_OUT];
    float kS = c->smoothCoef;

    if (numOut > SF_MAX_OUT) numOut = SF_MAX_OUT;
    if (numCh  > SF_MAX_OUT) numCh  = SF_MAX_OUT;
    if (numCh  < numOut)     numCh  = numOut;

    if (!s->initialized) {
        /* Erster Aufruf: kein Einblenden von Null aus, sofort auf Ziel */
        for (o = 0; o < SF_MAX_OUT; ++o)
            for (b = 0; b < SF_NUM_B; ++b)
                s->dec[o][b] = c->dec[o][b];
        s->initialized = 1;
    }

    smooth = sf_needs_smoothing(c, s);
    if (!smooth) {
        for (o = 0; o < numOut; ++o)
            for (b = 0; b < SF_NUM_B; ++b)
                s->dec[o][b] = c->dec[o][b];
    }

    for (i = 0; i < n; ++i) {
        /* Eingaenge zuerst lesen (In-Place-sicher) */
        a[0] = in[0][i];
        a[1] = in[1][i];
        a[2] = in[2][i];
        a[3] = in[3][i];

        /* A -> B */
        for (b = 0; b < SF_NUM_B; ++b) {
            float v = c->a2b[b][0] * a[0] + c->a2b[b][1] * a[1]
                    + c->a2b[b][2] * a[2] + c->a2b[b][3] * a[3];
            for (k = 0; k < SF_BIQ_PER_B; ++k)
                v = sf_biquad(&c->bq[b][k], s->z[b][k], v);
            B[b] = v;
        }

        /* Decoder-Matrix glaetten (nur solange noetig) */
        if (smooth) {
            for (o = 0; o < numOut; ++o)
                for (b = 0; b < SF_NUM_B; ++b)
                    s->dec[o][b] += kS * (c->dec[o][b] - s->dec[o][b]);
        }

        /* B -> Lautsprecher */
        for (o = 0; o < numOut; ++o)
            y[o] = s->dec[o][0] * B[0] + s->dec[o][1] * B[1]
                 + s->dec[o][2] * B[2] + s->dec[o][3] * B[3];

        if (lfe >= 0 && lfe < numOut)
            y[lfe] = sf_biquad(&c->lfeLP, s->lfeZ, y[lfe]);

        for (o = 0; o < numOut; ++o)
            out[o][i] = y[o];
        for (o = numOut; o < numCh; ++o)
            out[o][i] = 0.0f;
    }
}
