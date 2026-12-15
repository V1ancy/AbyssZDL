/*
 * abyss.c -- Abyss: a delay that turns into a reverb, MS-70CDR.
 *
 * After the idea of Valhalla Supermassive, cut down to six knobs. Cloud's
 * half-rate tank (22.05 kHz): five input diffusers, then an 8-line feedback
 * delay network, each line through its own allpass before a Hadamard mix.
 * Mode sets how the eight lines are spread; Warp stretches them and smears
 * them at once, so one knob goes from short distinct echoes to a long wash.
 *
 * Modes (named steps):
 *   Echo   the lines within 9 % of each other: a repeating echo that blurs
 *          with every pass, 155 .. 405 ms
 *   Bloom  the lines spread x0.46 .. x1: echoes that grow into a reverb
 *   Deep   the lines spread x0.31 .. x1, longer allpasses, more smear, slower
 *          and wider movement: a long dark wash
 *   Taps   a long multitap that becomes a reverb: eight taps on a grid of
 *          eighths of 690 ms, fed back through the mix. At Warp 0 they and all
 *          their repeats stay on the grid; Warp pulls them off it and diffuses
 *          the loop, so each pass blurs the rhythm further into a wash
 *
 * 6 knobs, all 0..100 except Mode (0..3):
 *   Mode  (params[5])  Echo / Bloom / Deep / Taps
 *   Warp  (params[6])  size x0.62 .. x1.62 and smear 0 .. full, together
 *                      (Taps: the taps off the grid and smear; length fixed)
 *   Fdbk  (params[7])  gain per pass: one repeat at 0, 100 holds the tail
 *   Tone  (params[8])  one-pole low-pass in the loop: dark .. open
 *   Mod   (params[9])  movement of the lines
 *   Mix   (params[10]) dry/wet
 *
 * Screen (zvis, MS-70CDR 2.10 and the G1on family): Cloud's eight puffs, one
 * per line, as big as the sound in it; the header shows the mode.
 *
 * Memory: about 580 KB of the ctx[3] arena (8 x 16384-sample lines, 8 x 1024
 * loop allpasses, 5 x 1024 diffusers, at the tank rate), cleared a piece per
 * callback (about 70 callbacks, 13 ms of dry signal).
 *
 * Safe-DSP (docs/SAFE-DSP-RULES.md): no switch, no math lib, no divide, no
 * float->unsigned cast, no writable statics, magic shuttle preserved. Tables
 * are const data.
 */

#include <stdint.h>

#include "../../airwindows/common/zoom_params.h"
#include "abyss_params.h"
#ifdef ABYSS_SCREEN
#include "../common/zvis.h"
#include "abyss_art.h"
#endif

#ifndef ABYSS_AUDIO_FUNC
#define ABYSS_AUDIO_FUNC Fx_DLY_Abyss
#endif

#ifdef ABYSS_HOST
typedef uintptr_t ab_word;
#else
typedef unsigned int ab_word;
#endif

#define AB_DO_PRAGMA(x) _Pragma(#x)
#define AB_EXPAND_PRAGMA(x) AB_DO_PRAGMA(x)
#define AB_CODE_SECTION(f) AB_EXPAND_PRAGMA(CODE_SECTION(f, ".audio"))
#define AB_INLINE(f) AB_EXPAND_PRAGMA(FUNC_ALWAYS_INLINE(f))

AB_CODE_SECTION(ABYSS_AUDIO_FUNC)

extern unsigned int _Fx_DLY_Abyss_Info[];

#define ZDL_PTR(type, word) ((type)(uintptr_t)(word))

#define AB_MAGIC   0x41425931u        /* 'ABY1' */
#define AB_VERSION 1u
#define AB_FXID    760u
#define AB_FS      44100.0f
#define AB_TFS     22050.0f
#define AB_NL      8
#define AB_LLEN    16384u             /* 743 ms per line at the tank's rate */
#define AB_LMASK   (AB_LLEN - 1u)
#define AB_ALEN    1024u
#define AB_AMASK   (AB_ALEN - 1u)
#define AB_DLEN    1024u
#define AB_DMASK   (AB_DLEN - 1u)
#define AB_ND      5
#define AB_CLEAR   2048u
#define AB_IN      0.35f
#define AB_OUT     1.0f               /* tank -> output: about the dry level at Mix 50 */
#define AB_HPK     0.0285f            /* the loop's low cut: 100 Hz at the tank rate */
#define AB_NMODE   4

/* each mode's line ratios at Warp 0 and at Warp 100 (the longest is the
 * mode's time). Taps: at Warp 0 an even grid of eighths, so the taps and all
 * their sums through the mix stay on the beat; Warp pulls them off the grid
 * and every pass then lands somewhere new: the rhythm melts into a reverb */
static const float AB_RAT0[AB_NMODE][AB_NL] = {
    { 0.917f, 0.927f, 0.938f, 0.951f, 0.962f, 0.974f, 0.987f, 1.000f },   /* Echo */
    { 0.46f,  0.53f,  0.61f,  0.68f,  0.76f,  0.84f,  0.92f,  1.00f  },   /* Bloom */
    { 0.31f,  0.39f,  0.48f,  0.57f,  0.67f,  0.77f,  0.88f,  1.00f  },   /* Deep */
    { 0.125f, 0.250f, 0.375f, 0.500f, 0.625f, 0.750f, 0.875f, 1.000f },   /* Taps */
};
static const float AB_RAT1[AB_NMODE][AB_NL] = {
    { 0.917f, 0.927f, 0.938f, 0.951f, 0.962f, 0.974f, 0.987f, 1.000f },
    { 0.46f,  0.53f,  0.61f,  0.68f,  0.76f,  0.84f,  0.92f,  1.00f  },
    { 0.31f,  0.39f,  0.48f,  0.57f,  0.67f,  0.77f,  0.88f,  1.00f  },
    { 0.163f, 0.229f, 0.347f, 0.441f, 0.571f, 0.683f, 0.829f, 1.000f },
};
/* the mode's longest line at Warp 50, tank samples (250, 330, 380, 690 ms) */
static const float AB_TBASE[AB_NMODE] = { 5512.0f, 7276.0f, 8379.0f, 15215.0f };
/* how much Warp stretches the time (log2 range); Taps keeps its length */
static const float AB_WS[AB_NMODE]  = { 1.4f, 1.4f, 1.4f, 0.0f };
/* input diffusion at Warp 100 */
static const float AB_GD[AB_NMODE]  = { 0.55f, 0.70f, 0.75f, 0.45f };
/* loop allpass: base + Warp x add */
static const float AB_GLB[AB_NMODE] = { 0.00f, 0.20f, 0.40f, 0.05f };
static const float AB_GLW[AB_NMODE] = { 0.30f, 0.40f, 0.30f, 0.55f };
/* movement: depth (tank samples at Mod 100) and rate scale */
static const float AB_MD[AB_NMODE]  = { 10.0f, 24.0f, 40.0f, 16.0f };
static const float AB_MR[AB_NMODE]  = { 1.0f, 0.8f, 0.45f, 0.7f };
/* the damping's opening (Deep is darker) */
static const float AB_TN[AB_NMODE]  = { 1.0f, 0.9f, 0.65f, 0.95f };
/* loop allpass lengths; Deep doubles them */
static const uint32_t AB_LAP[AB_NL] = { 503u, 211u, 397u, 263u, 449u, 307u, 353u, 239u };
static const float AB_LFO[AB_NL] = { 0.11f, 0.17f, 0.13f, 0.23f, 0.19f, 0.29f, 0.07f, 0.31f };
static const float AB_ROUND[9] = { 1.0f, 0.9922f, 0.9682f, 0.9270f, 0.8660f, 0.7806f, 0.6614f, 0.4841f, 0.0f };

#define AB_CY        25
#define AB_CELL_MODE 38u               /* header: the mode's name (line 1, cell 6) */

typedef struct AbState {
    uint32_t magic, version;
    uint32_t clearPos, ready;
    uint32_t wp, awp, dwp;
    uint32_t step, mode, snap;
    float dl[AB_NL];
    float g[AB_NL];
    float gk[AB_NL], fk[AB_NL];
    uint32_t ok[AB_NL], ak[AB_NL];
    float lp[AB_NL], hp[AB_NL];
    float ph[AB_NL];
    float inG;
    float xa, oL, oR;
    float lev[AB_NL];
    float warp;
#ifdef ABYSS_SCREEN
    unsigned char ln[64];
    ZvState z;
#endif
    float dif[AB_ND][AB_DLEN];
    float lap[AB_NL][AB_ALEN];
    float line[AB_NL][AB_LLEN];
} AbState;

AB_INLINE(ab_abs)
static inline float ab_abs(float x) { return x < 0.0f ? -x : x; }

AB_INLINE(ab_rcp)
static inline float ab_rcp(float x)
{
#ifdef __TI_COMPILER_VERSION__
    float y = _rcpsp(x);
    y = y * (2.0f - x * y);
    return y * (2.0f - x * y);
#else
    union { float f; uint32_t u; } c;
    c.f = x;
    c.u = 0x7EF311C7u - c.u;
    float y = c.f;
    y = y * (2.0f - x * y);
    y = y * (2.0f - x * y);
    return y * (2.0f - x * y);
#endif
}

/* 2^x for x in -40..40 */
AB_INLINE(ab_exp2)
static inline float ab_exp2(float x)
{
    int i = (int)x;
    if ((float)i > x) i--;
    float fr = (x - (float)i) * 0.69314718f;
    union { float f; uint32_t u; } c;
    c.u = (uint32_t)(i + 127) << 23;
    return c.f * (1.0f + fr * (1.0f + fr * (0.5f + fr * (0.16666667f + fr * (0.041666668f + fr * 0.0083333338f)))));
}

#ifdef ABYSS_SCREEN
AB_INLINE(ab_hrun)
static inline void ab_hrun(ZvState *z, int x0, int x1, int y, int every)
{
    int x;
    if ((unsigned)y >= (unsigned)ZV_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 > ZV_W - 1) x1 = ZV_W - 1;
    if (x1 < x0) return;
    {
        unsigned char m = (unsigned char)(1u << (y & 7));
        unsigned char *row = &z->frame[(y >> 3) * ZV_W];
        row[x0] |= m; row[x1] |= m;
        if (every == 4 && (y & 1)) return;
        x = x0 + ((x0 + (every == 4 ? (y & 2) : y)) & (every - 1));
        for (; x <= x1; x += every) row[x] |= m;
    }
}
#endif

/* soft clip for the wet signal, flat past +-3 */
AB_INLINE(ab_sat)
static inline float ab_sat(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) * ab_rcp(27.0f + 9.0f * x2);
}

AB_INLINE(ab_sin1)
static inline float ab_sin1(float p)
{
    float x = p < 0.5f ? p * 4.0f - 1.0f : 3.0f - p * 4.0f;
    float y = x * (2.0f - ab_abs(x));
    return -(y * (0.775f + 0.225f * ab_abs(y)));
}

void ABYSS_AUDIO_FUNC(ab_word *ctx)
{
    float *params = ZDL_PTR(float *, ctx[1]);
    float *fxBuf  = ZDL_PTR(float *, ctx[5]);

    ab_word *magicSrc = ZDL_PTR(ab_word *, ctx[12]);
    ab_word *magicDst = ZDL_PTR(ab_word *, *(ab_word *)ZDL_PTR(ab_word *, ctx[11]));
    *magicDst = *magicSrc;

    if (params[0] < 0.5f) return;

    volatile ab_word *desc = ZDL_PTR(volatile ab_word *, ctx[3]);
    if (!desc) return;
    uintptr_t base = (uintptr_t)desc[0];
    uintptr_t end  = (uintptr_t)desc[1];
    if (base == 0u || end <= base) return;
    if ((base & 3u) != 0u) return;
    if (base + sizeof(AbState) > end) return;

    AbState *st = (AbState *)base;
    int k;

    if (st->magic != AB_MAGIC || st->version != AB_VERSION) {
        st->magic = AB_MAGIC;
        st->version = AB_VERSION;
        st->clearPos = 0u; st->ready = 0u;
        st->wp = st->awp = st->dwp = 0u;
        st->step = 0u; st->mode = 1u; st->snap = 1u;
        for (k = 0; k < AB_NL; k++) {
            st->dl[k] = AB_RAT0[1][k] * AB_TBASE[1]; st->lp[k] = st->hp[k] = 0.0f; st->g[k] = 0.5f;
            st->ph[k] = (float)k * 0.125f; st->lev[k] = 0.0f;
        }
        st->inG = 1.0f;
        st->xa = st->oL = st->oR = 0.0f;
        st->warp = 0.5f;
#ifdef ABYSS_SCREEN
        zv_init(&st->z, AB_FXID, _Fx_DLY_Abyss_Info);
#endif
        return;
    }
    if (!st->ready) {
        float *w = &st->dif[0][0];
        uint32_t total = (uint32_t)((sizeof(st->dif) + sizeof(st->lap) + sizeof(st->line)) >> 2);
        uint32_t i, e = st->clearPos + AB_CLEAR;
        if (e > total) e = total;
        for (i = st->clearPos; i < e; i++) w[i] = 0.0f;
        st->clearPos = e;
        if (e >= total) st->ready = 1u;
        return;
    }

    int mode = (int)(zoom_param_norm01(params[ABYSS_MODE_SLOT], ABYSS_MODE_UI_DEFAULT * 0.01f) * 100.0f + 0.5f);
    if (mode < 0) mode = 0;
    if (mode > AB_NMODE - 1) mode = AB_NMODE - 1;
    float warp = zoom_param_norm01(params[ABYSS_WARP_SLOT], ABYSS_WARP_DEFAULT_NORM);
    float fb   = zoom_param_norm01(params[ABYSS_FDBK_SLOT], ABYSS_FDBK_DEFAULT_NORM);
    float tone = zoom_param_norm01(params[ABYSS_TONE_SLOT], ABYSS_TONE_DEFAULT_NORM);
    float mod  = zoom_param_norm01(params[ABYSS_MOD_SLOT],  ABYSS_MOD_DEFAULT_NORM);
    float mix  = zoom_param_norm01(params[ABYSS_MIX_SLOT],  ABYSS_MIX_DEFAULT_NORM);
    int hold = fb > 0.995f;

    /* --- per callback --- */
    float scale = AB_TBASE[mode] * ab_exp2((warp - 0.5f) * AB_WS[mode]);  /* x0.62 .. x1.62; Taps fixed */
    float depth = mod * mod * AB_MD[mode];
    float rate = (0.3f + 1.4f * mod) * AB_MR[mode];
    float gD = AB_GD[mode] * warp;
    float gL = AB_GLB[mode] + AB_GLW[mode] * warp;
    uint32_t apSh = mode == 2 ? 1u : 0u;
    /* gain per pass at the network's mean loop: log2 -2.5 (x0.18, a repeat or two) .. -0.005 */
    float om = 1.0f - fb;
    float lgRef = -(0.005f + 2.5f * om * om);
    float aTone = hold ? 1.0f : (0.15f + 0.85f * tone) * AB_TN[mode];
    float hpK = hold ? 0.002f : AB_HPK;
    float *gain = st->gk, *frac = st->fk;
    uint32_t *off = st->ok, *apl = st->ak;
    float lsum = 0.0f;
    for (k = 0; k < AB_NL; k++) {
        apl[k] = AB_LAP[k] << apSh;
        float tgt = (AB_RAT0[mode][k] + (AB_RAT1[mode][k] - AB_RAT0[mode][k]) * warp) * scale;
        if (st->snap) st->dl[k] = tgt;                         /* first callback: the right lengths at once */
        st->dl[k] += (tgt - st->dl[k]) * 0.0015f;              /* ~120 ms: a tape-like stretch */
        st->ph[k] += AB_LFO[k] * rate * (8.0f / AB_FS);
        if (st->ph[k] >= 1.0f) st->ph[k] -= 1.0f;
        /* an allpass delays by its own length too: take it off the line, so the
         * loop (line + allpass) is exactly the mode's length and Taps stays on its grid */
        float d = st->dl[k] - (float)apl[k] + depth * ab_sin1(st->ph[k]) + depth + 2.0f;
        int di = (int)d;
        frac[k] = d - (float)di;
        off[k] = (uint32_t)di;
        lsum += st->dl[k];
    }
    st->snap = 0u;
    float iref = ab_rcp(lsum * 0.125f);
    for (k = 0; k < AB_NL; k++) {
        if (((st->wp >> 3) & 3u) == ((uint32_t)k & 3u) || hold || st->mode != (uint32_t)mode) {
            float L = st->dl[k];
            st->g[k] = hold ? 1.0f : ab_exp2(lgRef * L * iref);
        }
        gain[k] = st->g[k];
    }
    st->mode = (uint32_t)mode;
    st->warp = warp;
    float inT = hold ? 0.0f : 1.0f;
    float wetG = mix, dryG = 1.0f - mix;

    uint32_t wp = st->wp, awp = st->awp, dwp = st->dwp;
    float inG = st->inG;
    float xa = st->xa, oL = st->oL, oR = st->oR;
    float lpS[AB_NL], hpS[AB_NL];
    for (k = 0; k < AB_NL; k++) { lpS[k] = st->lp[k]; hpS[k] = st->hp[k]; }
    int fr;
    for (fr = 0; fr < 8; fr += 2) {
        float x0 = 0.5f * (fxBuf[fr] + fxBuf[fr + 8]), x1 = 0.5f * (fxBuf[fr + 1] + fxBuf[fr + 9]);
        float x = 0.25f * (xa + x1) + 0.5f * x0;
        xa = x1;
        inG += (inT - inG) * 0.001f;
        x *= inG;

        /* five serial diffusers, 11 .. 43 ms (130 ms in all): Warp smears the
         * attack. Their output is blended in by Warp, so at 0 the input reaches
         * the lines at once and the first echo comes at the lines' time */
        {
            float xd = x;
            float b0 = st->dif[0][(dwp - 241u) & AB_DMASK], b1 = st->dif[1][(dwp - 383u) & AB_DMASK];
            float b2 = st->dif[2][(dwp - 557u) & AB_DMASK], b3 = st->dif[3][(dwp - 739u) & AB_DMASK];
            float b4 = st->dif[4][(dwp - 947u) & AB_DMASK];
            float v0 = x + gD * b0;  x = b0 - gD * v0;  st->dif[0][dwp] = v0;
            float v1 = x + gD * b1;  x = b1 - gD * v1;  st->dif[1][dwp] = v1;
            float v2 = x + gD * b2;  x = b2 - gD * v2;  st->dif[2][dwp] = v2;
            float v3 = x + gD * b3;  x = b3 - gD * v3;  st->dif[3][dwp] = v3;
            float v4 = x + gD * b4;  x = b4 - gD * v4;  st->dif[4][dwp] = v4;
            dwp = (dwp + 1u) & AB_DMASK;
            x = xd + (x - xd) * warp;
        }

        float o[AB_NL];
#pragma UNROLL(8)
        for (k = 0; k < AB_NL; k++) {
            uint32_t i0 = (wp - off[k]) & AB_LMASK;
            float a = st->line[k][i0], b = st->line[k][(i0 - 1u) & AB_LMASK];
            float y = a + (b - a) * frac[k];
            lpS[k] += (y - lpS[k]) * aTone;                     /* Tone: the highs */
            hpS[k] += (lpS[k] - hpS[k]) * hpK;                  /* 100 Hz low cut */
            y = lpS[k] - hpS[k];
            float c = st->lap[k][(awp - apl[k]) & AB_AMASK];
            float v = y + gL * c;
            st->lap[k][awp] = v;
            o[k] = c - gL * v;
        }
        awp = (awp + 1u) & AB_AMASK;
        float a0 = o[0] + o[1], a1 = o[0] - o[1], a2 = o[2] + o[3], a3 = o[2] - o[3];
        float a4 = o[4] + o[5], a5 = o[4] - o[5], a6 = o[6] + o[7], a7 = o[6] - o[7];
        float b0 = a0 + a2, b1 = a1 + a3, b2 = a0 - a2, b3 = a1 - a3;
        float b4 = a4 + a6, b5 = a5 + a7, b6 = a4 - a6, b7 = a5 - a7;
        float m[AB_NL];
        m[0] = b0 + b4; m[1] = b1 + b5; m[2] = b2 + b6; m[3] = b3 + b7;
        m[4] = b0 - b4; m[5] = b1 - b5; m[6] = b2 - b6; m[7] = b3 - b7;
        float xi = x * AB_IN;
#pragma UNROLL(8)
        for (k = 0; k < AB_NL; k++)
            st->line[k][wp] = gain[k] * m[k] * 0.35355339f + ((k & 1) ? -xi : xi);
        wp = (wp + 1u) & AB_LMASK;

        float wL = (o[0] + o[1] + o[2] + o[3] - o[4] - o[5] - o[6] - o[7]) * AB_OUT;
        float wR = (o[0] - o[1] + o[2] - o[3] + o[4] - o[5] + o[6] - o[7]) * AB_OUT;
        fxBuf[fr]      = dryG * fxBuf[fr]      + wetG * ab_sat(0.5f * (oL + wL));
        fxBuf[fr + 8]  = dryG * fxBuf[fr + 8]  + wetG * ab_sat(0.5f * (oR + wR));
        fxBuf[fr + 1]  = dryG * fxBuf[fr + 1]  + wetG * ab_sat(wL);
        fxBuf[fr + 9]  = dryG * fxBuf[fr + 9]  + wetG * ab_sat(wR);
        oL = wL; oR = wR;
        if (fr == 6) for (k = 0; k < AB_NL; k++) {
            float pk = ab_abs(o[k]);
            st->lev[k] = pk > st->lev[k] ? pk : st->lev[k] * 0.99f;
        }
    }
    st->wp = wp; st->awp = awp; st->dwp = dwp;
    st->inG = inG;
    st->xa = xa; st->oL = oL; st->oR = oR;
    for (k = 0; k < AB_NL; k++) {
        float l = lpS[k], h = hpS[k];
        if (l < 1e-20f && l > -1e-20f) l = 0.0f;
        if (h < 1e-20f && h > -1e-20f) h = 0.0f;
        st->lp[k] = l; st->hp[k] = h;
    }

#ifdef ABYSS_SCREEN
    /* --- the screen: one piece of the frame per callback --- */
    {
        unsigned int *info = _Fx_DLY_Abyss_Info;
        int visible = zv_visible(&st->z, (const uintptr_t *)ctx);
        zv_service(&st->z, info, visible);
        if (!visible) { st->step = 0u; return; }
        if (st->z.phase != ZV_IDLE) return;
        if (st->step == 0u) {
            uint32_t i;
            for (i = 0u; i < 512u; i++) {
                st->z.frame[i] = (unsigned char)((i >> 7) == 1u ? 0x10u : 0u);
                st->z.frame[512u + i] = ABY_BG[i];
            }
            st->step = 1u;
            return;
        }
        if (st->step == 1u) {                          /* the header: the mode */
            uint32_t i, c;
            unsigned char *ln = st->ln;
            for (i = 0u; i < 64u; i++) ln[i] = ABY_TAGS[i];
            for (i = 0u; i < ABY_NAME_W; i++)
                ln[AB_CELL_MODE + i] = ABY_MODE_N[st->mode * ABY_NAME_W + i];
            for (i = 0u; i < 64u; i++) {
                uint32_t gl = ln[i], x = 1u + 4u * (i & 31u), sh = (i >> 5) * 6u;
                if (!gl) continue;
                for (c = 0u; c < 3u; c++) {
                    uint32_t v = (uint32_t)ABY_FONT[3u * gl + c] << sh;
                    st->z.frame[x + c] |= (unsigned char)v;
                    st->z.frame[ZV_W + x + c] |= (unsigned char)(v >> 8);
                }
            }
            st->step = 2u;
            return;
        }
        {                                              /* the puffs, one a callback (steps 2..9) */
            float m = 0.0005f;
            int k0 = (int)(st->step - 2u);
            int every = st->warp > 0.5f ? 2 : 4;
            for (k = 0; k < AB_NL; k++) if (st->lev[k] > m) m = st->lev[k];
            float sc = ab_rcp(m);
            for (k = k0; k < k0 + 1; k++) {
                float lv = st->lev[k] * sc;
                float rx = 5.0f + 8.0f * lv;
                int ry = 2 + (int)(5.0f * lv);
                float iry = ab_rcp((float)ry + 0.5f) * 8.0f;
                int cx = 15 + 14 * k + (int)(3.0f * ab_sin1(st->ph[k]));
                int cy = AB_CY + ((k & 1) ? 3 : -2) + (int)(1.5f * ab_sin1(st->ph[k] + 0.25f >= 1.0f ? st->ph[k] - 0.75f : st->ph[k] + 0.25f));
                int dy;
                for (dy = -ry; dy <= ry; dy++) {
                    int ri = (int)((float)(dy < 0 ? -dy : dy) * iry);
                    int hw = (int)(rx * AB_ROUND[ri > 8 ? 8 : ri]);
                    int edge = dy == -ry || dy == ry;
                    ab_hrun(&st->z, cx - hw, cx + hw, cy + dy, edge ? 1 : every);
                }
            }
            if (st->step < 9u) { st->step++; return; }
#ifdef ABYSS_HOST
            { extern void ab_host_frame(const unsigned char *f); ab_host_frame(st->z.frame); }
#endif
            zv_submit(&st->z);
            st->step = 0u;
        }
    }
#endif
}
