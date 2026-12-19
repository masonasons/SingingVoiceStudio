// controls.h -- the voice controls the song settings and the track dialog
// offer, as VocalWriter exposes them: (key, engine call, default, low, high,
// label, hint).
//
// The defaults are VocalWriter's engine's own, read out of its context after
// InitDefaultVoiceCntrls has run. A control is sent only when it differs from
// its default, so a song that sets none of them sounds exactly as it did
// before they existed. The other engines take what they can from them: the
// vibrato, the detune and the portamento all become part of the pitch curve
// (see pitch.h); of the others the SSI-263 takes the colour and SharpVox the
// breath (voice_control_reaches).
#pragma once

#include <map>
#include <string>

#include "voices/family.h"
#include "voices/singer.h"

namespace svs {

struct VoiceControl {
    const char *key;
    const char *call;     // VocalWriter's own name for it
    int def;
    int lo;
    int hi;
    const char *label;
    const char *hint;
    int VoiceStyle::*field;
};

inline const VoiceControl *voice_controls(size_t *count) {
    static const VoiceControl table[] = {
        {"color", "Speech_Color", 95, 0, 127, "Colour",
         "brighter voice as it rises; VocalWriter used 95",
         &VoiceStyle::color},
        {"vibrato", "Speech_VibDepth", 31, 0, 127, "Vibrato depth",
         "0 for no vibrato, VocalWriter used 31",
         &VoiceStyle::vibrato},
        {"vibrato_rate", "Speech_VibFreq", 47, 0, 127, "Vibrato rate",
         "how fast it wavers; VocalWriter used 47",
         &VoiceStyle::vibrato_rate},
        {"chorus", "Speech_Chorus", 0, 0, 127, "Chorus",
         "thickens the voice; 0 adds none, VocalWriter used 0",
         &VoiceStyle::chorus},
        {"breath", "Speech_Breath", 0, 0, 127, "Breath",
         "adds air to the tone; 0 leaves the voice its own, VocalWriter used 0",
         &VoiceStyle::breath},
        {"detune", "Speech_Detune", 0, -8192, 8191, "Detune",
         "a shade sharp or flat; 0 for neither, VocalWriter used 0",
         &VoiceStyle::detune},
        {"portamento", "Speech_Portamento", 0, 0, 127, "Portamento",
         "glide between notes; 0 goes straight there, VocalWriter used 40",
         &VoiceStyle::portamento},
    };
    *count = sizeof table / sizeof table[0];
    return table;
}

//: Whether a voice control reaches a voice. VocalWriter's voices take them
//: all, an instrument none; DECtalk keeps a vibrato of its own.
inline bool voice_control_reaches(const VoiceControl &c, int voice) {
    if (is_vocalwriter_voice(voice)) return true;
    if (is_instrument(voice)) return false;
    int engine = voice / kFamilySpan * kFamilySpan;
    if (c.field == &VoiceStyle::color) return engine == kSsi263Base;
    if (c.field == &VoiceStyle::breath) return engine == kSharpVoxBase;
    if (c.field == &VoiceStyle::chorus) return false;
    if (c.field == &VoiceStyle::vibrato || c.field == &VoiceStyle::vibrato_rate) return engine != kDectalkBase;
    return true;
}

//: Clamp every control into its range.
inline VoiceStyle clean_voice(const VoiceStyle &v) {
    size_t n;
    const VoiceControl *c = voice_controls(&n);
    VoiceStyle out = v;
    for (size_t i = 0; i < n; ++i) {
        int x = out.*(c[i].field);
        out.*(c[i].field) = x < c[i].lo ? c[i].lo : x > c[i].hi ? c[i].hi : x;
    }
    return out;
}

//: The controls a part sings with: the song's, with its `own` put in.
inline VoiceStyle voice_with(const VoiceStyle &song, const OwnControls &own) {
    size_t n;
    const VoiceControl *c = voice_controls(&n);
    VoiceStyle out = song;
    for (size_t i = 0; i < n; ++i) {
        auto it = own.find(c[i].key);
        if (it != own.end()) out.*(c[i].field) = it->second;
    }
    return clean_voice(out);
}

}  // namespace svs
