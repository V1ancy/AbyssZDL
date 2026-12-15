/* Generated from manifest.json. Do not edit by hand. */
#ifndef ABYSS_PARAMS_H
#define ABYSS_PARAMS_H

#define ABYSS_PARAM_COUNT 6

#define ABYSS_MODE_INDEX 0
#define ABYSS_MODE_SLOT 5
#define ABYSS_MODE_TYPE_KNOB 1
#define ABYSS_MODE_UI_MIN 0
#define ABYSS_MODE_UI_MAX 3
#define ABYSS_MODE_UI_DEFAULT 1
#define ABYSS_MODE_AUDIO_MIN 0.0f
#define ABYSS_MODE_AUDIO_MAX 1.0f
#define ABYSS_MODE_DEFAULT_NORM 0.333333333f

#define ABYSS_WARP_INDEX 1
#define ABYSS_WARP_SLOT 6
#define ABYSS_WARP_TYPE_KNOB 1
#define ABYSS_WARP_UI_MIN 0
#define ABYSS_WARP_UI_MAX 100
#define ABYSS_WARP_UI_DEFAULT 50
#define ABYSS_WARP_AUDIO_MIN 0.0f
#define ABYSS_WARP_AUDIO_MAX 1.0f
#define ABYSS_WARP_DEFAULT_NORM 0.5f

#define ABYSS_FDBK_INDEX 2
#define ABYSS_FDBK_SLOT 7
#define ABYSS_FDBK_TYPE_KNOB 1
#define ABYSS_FDBK_UI_MIN 0
#define ABYSS_FDBK_UI_MAX 100
#define ABYSS_FDBK_UI_DEFAULT 55
#define ABYSS_FDBK_AUDIO_MIN 0.0f
#define ABYSS_FDBK_AUDIO_MAX 1.0f
#define ABYSS_FDBK_DEFAULT_NORM 0.55f

#define ABYSS_TONE_INDEX 3
#define ABYSS_TONE_SLOT 8
#define ABYSS_TONE_TYPE_KNOB 1
#define ABYSS_TONE_UI_MIN 0
#define ABYSS_TONE_UI_MAX 100
#define ABYSS_TONE_UI_DEFAULT 60
#define ABYSS_TONE_AUDIO_MIN 0.0f
#define ABYSS_TONE_AUDIO_MAX 1.0f
#define ABYSS_TONE_DEFAULT_NORM 0.6f

#define ABYSS_MOD_INDEX 4
#define ABYSS_MOD_SLOT 9
#define ABYSS_MOD_TYPE_KNOB 1
#define ABYSS_MOD_UI_MIN 0
#define ABYSS_MOD_UI_MAX 100
#define ABYSS_MOD_UI_DEFAULT 30
#define ABYSS_MOD_AUDIO_MIN 0.0f
#define ABYSS_MOD_AUDIO_MAX 1.0f
#define ABYSS_MOD_DEFAULT_NORM 0.3f

#define ABYSS_MIX_INDEX 5
#define ABYSS_MIX_SLOT 10
#define ABYSS_MIX_TYPE_KNOB 1
#define ABYSS_MIX_UI_MIN 0
#define ABYSS_MIX_UI_MAX 100
#define ABYSS_MIX_UI_DEFAULT 40
#define ABYSS_MIX_AUDIO_MIN 0.0f
#define ABYSS_MIX_AUDIO_MAX 1.0f
#define ABYSS_MIX_DEFAULT_NORM 0.4f
int ZDL_GetLabel_0(unsigned int value, char *out) {
    const char *s; int i;
    if (value <= 0u) s = "Echo";
    else if (value <= 1u) s = "Bloom";
    else if (value <= 2u) s = "Deep";
    else s = "Taps";
    for (i=0; i<7; ++i) { out[i]=s[i]; if (!s[i]) return i; }
    out[7]=0; return 7;
}

#endif /* ABYSS_PARAMS_H */
