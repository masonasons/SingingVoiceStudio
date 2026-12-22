// sharpvox.cpp -- SharpVox TTS's voices, singing.
//
// SharpVox (third_party/SharpVoxTTS, MIT) is a formant synthesiser in the
// manner of Klatt's, with DECtalk's phonemes and voices modelled on DECtalk's.
// It is compiled into the program (cmake/engines/sharpvox.cmake) and needs no
// data: its dictionary is for reading text, which nothing here does.
//
// It is driven one level below text, as its own singing notation drives it
// ("[l<80>AA<520,C4>]", DOCUMENTATION.md): the phonemes go to
// AudioProcessor_ProcessSinging as tokens, which lays them out in a clause
// plan with no rules of its own applied; SpeechRenderer turns the plan into
// frames of formant targets and Synthesizer each frame into samples. Three
// things are put in between:
//
//   The lengths. A plan counts in frames of 5 ms, and a phoneme is a whole
//   number of them. Each phoneme is given the frames that bring its end
//   nearest to where syllable_lengths puts it, counted from the start of the
//   phrase, so the rounding never adds up and every note starts on its frame.
//
//   The pitch. Each frame's F0 is replaced with the studio's pitch curve
//   (pitch.h), so the notes, bends, detune, glides and vibrato are the
//   studio's, as they are for DECtalk's and Microsoft's voices, rather than
//   SharpVox's own portamento and vibrato. The engine's F0 is a log code, 256
//   to the octave above 25 Hz, in whole units (4.7 cents); the fraction left
//   over is carried into the next frame, and the synthesiser glides from
//   frame to frame, so a held note averages out exactly on its pitch.
//
//   The breath. SharpVox's voice is as loud as the pressure behind it is
//   above the least that sets the folds going at that pitch, which rises
//   with the pitch. Its own singer sets the pressure note by note and lets it
//   sag through a phrase, and the pitch follows it. Here every frame is given
//   the same multiple of the threshold at the curve's pitch, planned at that
//   pressure, so the pitch is the curve's alone and the loudness the same on
//   every note, up to the most pressure a frame carries (2.55 of a full
//   breath, near 2.5 times a voice's speaking pitch), above which a note is
//   softer.
//
// The synthesiser's output stage is lowered by 12 dB where it is compiled
// (sharpvox.cmake): sung vowels held at full voice go past its 16-bit full
// scale, which it clips. The 12 dB are given back here, in floats.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "core/phonology.h"
#include "voices/family.h"
#include "voices/pitch.h"

#include "AudioProcessor.h"
#include "PhonemeDefs.h"
#include "SpeechRenderer.h"
#include "SynthData.h"
#include "Synthesizer.h"
#include "VoiceData.h"
#include "VoicePresets.h"

namespace svs {

namespace {

//: the rate the engine is tuned at; resampled to the program's own after
constexpr int kEngineRate = Synthesizer_kDefaultSampleRate;
// Pressure as multiple of phonation threshold. At 4.8 the synth's level and
// spectral balance are those of a full breath at speaking pitch, on any note.
constexpr double kPthMultiple = 4.8;
//: what sharpvox.cmake takes off the synthesiser's output stage
constexpr double kOutputCut = 4.0;

// The voices: SharpVox's own presets, named as its [:voice] command names
// them, Paul being its baseline voice and Dan the same one shaped by a profile
// of its own. The gains even them out: each was sung
// through ten vowels on notes across its range and scaled so that its median
// peak is 0.5, as DECtalk's and the SSI-263's are (sharpvox_sing_test
// --levels). Pirate is rough and Whisper whispers, as they do in SharpVox.
struct Voice {
    const char *name;
    const char *preset;
    double gain;
};
const Voice kVoices[] = {
    {"Paul", "paul", 1.24},       {"Beth", "beth", 1.18},   {"Chris", "chris", 1.51},
    {"Deborah", "deborah", 1.16}, {"Jack", "jack", 1.44},   {"Jess", "jess", 1.15},
    {"John", "john", 1.41},       {"Matt", "matt", 1.76},   {"Pirate", "pirate", 0.55},
    {"Tommy", "tommy", 0.85},     {"Whisper", "whisper", 1.60},
    {"Dan", "dan", 1.86},
};
constexpr int kVoiceCount = int(sizeof kVoices / sizeof kVoices[0]);

// VocalWriter's fifty-seven phonemes as SharpVox's, which are DECtalk's and
// so very nearly the same set. VocalWriter's UX (bUd) is SharpVox's AH; its
// glottal stops Q and QX are SharpVox's QX, and its flap DD SharpVox's DX
// (SharpVox's own DD is the unreleased d of "and"). O, the first part of OY,
// is sung as AO.
struct PhoneMap {
    const char *vw;
    int16_t phon;
};
const PhoneMap kPhoneMap[] = {
    {"IY", _IY_}, {"IH", _IH_}, {"EH", _EH_}, {"AE", _AE_},
    {"AA", _AA_}, {"UX", _AH_}, {"AO", _AO_}, {"UH", _UH_},
    {"AX", _AX_}, {"ER", _ER_}, {"EY", _EY_}, {"AY", _AY_},
    {"OY", _OY_}, {"AW", _AW_}, {"OW", _OW_}, {"UW", _UW_},
    {"YU", _YU_}, {"IR", _IR_}, {"XR", _XR_}, {"AR", _AR_},
    {"OR", _OR_}, {"UR", _UR_}, {"IX", _IX_}, {"%", _SIL_},
    {"RX", _RX_}, {"LX", _LX_}, {"EL", _EL_}, {"EN", _EN_},
    {"w", _W_},   {"y", _Y_},   {"r", _R_},   {"l", _L_},
    {"h", _HH_},  {"m", _M_},   {"n", _N_},   {"NG", _NG_},
    {"f", _F_},   {"v", _V_},   {"TH", _TH_}, {"DH", _DH_},
    {"s", _S_},   {"z", _Z_},   {"SH", _SH_}, {"ZH", _ZH_},
    {"p", _P_},   {"b", _B_},   {"t", _T_},   {"d", _D_},
    {"k", _K_},   {"g", _G_},   {"CH", _CH_}, {"JH", _JH_},
    {"TX", _TX_}, {"Q", _QX_},  {"QX", _QX_}, {"DD", _DX_},
    {"O", _AO_},
};

const PhoneMap *find_map(const std::string &symbol) {
    std::string s = palette_alias(symbol);   // OH and DX, as VocalWriter's MIDI files spell them
    for (const PhoneMap &m : kPhoneMap)
        if (s == m.vw) return &m;
    return nullptr;
}

VoiceData voice_data(int v) {
    VoiceData data;
    VoiceData_Init(&data);
    VoicePresets_TryGet(kVoices[v].preset, &data);
    return data;
}

// The engine's C states, released however the phrase ends
struct Synth {
    SynthesizerState s;
    Synth() { Synthesizer_Init(&s, kEngineRate); }
    ~Synth() { Synthesizer_Free(&s); }
    Synth(const Synth &) = delete;
    Synth &operator=(const Synth &) = delete;
};
struct Processor {
    AudioProcessorState s;
    explicit Processor(const VoiceData &v) { AudioProcessor_Init(&s, &v); }
    ~Processor() { AudioProcessor_Free(&s); }
    Processor(const Processor &) = delete;
    Processor &operator=(const Processor &) = delete;
};
struct Plan {
    ClausePlan p;
    Plan() { ClausePlan_Init(&p); }
    ~Plan() { ClausePlan_Free(&p); }
    Plan(const Plan &) = delete;
    Plan &operator=(const Plan &) = delete;
};

class SharpVoxSinger : public Singer {
public:
    explicit SharpVoxSinger(int v) : v_(v), voice_(voice_data(v)) {}

    Sung sing(const Phrase &phrase) override {
        Sung sung;
        if (phrase.notes.empty()) return sung;
        PitchCurve curve(phrase);
        auto synth = std::make_unique<Synth>();
        set_up(&synth->s);
        const double frame = double(synth->s.SampFrameLen) / kEngineRate;

        // One token for each phoneme, and where each is to end, in frames from
        // the first note's start. A note with nothing in it is a silence.
        std::vector<PhonemeToken> tokens;
        std::vector<long> ends;
        uint8_t breath = uint8_t(std::lround(std::clamp(phrase.style.breath, 0, 127) * 100.0 / 127.0));
        for (size_t i = 0; i < phrase.notes.size(); ++i) {
            const SungNote &n = phrase.notes[i];
            double at = curve.note_start(i) * 1000.0;
            bool any = false;
            for (size_t k = 0; k < n.phonemes.size(); ++k) {
                double ms = k < n.durations_ms.size() ? n.durations_ms[k] : 0.0;
                at += ms;
                const PhoneMap *m = find_map(n.phonemes[k]);
                if (!m) continue;
                tokens.push_back(token(m->phon, tokens.empty(), breath));
                ends.push_back(std::lround(at / 1000.0 / frame));
                any = true;
            }
            if (!any) {
                tokens.push_back(token(_SIL_, tokens.empty(), breath));
                ends.push_back(std::lround(curve.note_end(i) / frame));
            }
        }

        // The plan: a frame of silence, the tokens, and SharpVox's own 150 ms
        // of silence after them for the last sound to die away in.
        Plan plan;
        {
            Processor processor(voice_);
            AudioProcessor_ProcessSinging(&processor.s, tokens.data(), int32_t(tokens.size()), &plan.p);
        }
        long done = 0;
        for (size_t t = 0; t < tokens.size(); ++t) {
            long frames = std::max(1L, ends[t] - done);
            plan.p.DurBuf[t + 1] = int32_t(frames);
            done += frames;
        }
        const int lead = plan.p.DurBuf[0];

        std::vector<int16_t> pcm;

        struct Render {
            SynthesizerState *synth;
            const PitchCurve *curve;
            std::vector<int16_t> *pcm;
            double frame, offset_hz, base_hz, carry;
            long index, lead;
            bool failed;
        } r{&synth->s, &curve, &pcm, frame, double(voice_.PitchOffsetHz), double(voice_.PitchHz), 0.0, 0, lead, false};
        // C renderer must not be unwound through, so nothing may throw out of here
        auto on_frame = [](const Frame *f, void *user) -> bool {
            Render &r = *static_cast<Render *>(user);
            size_t at = r.pcm->size();
            try {
                r.pcm->resize(at + size_t(r.synth->SampFrameLen));
            } catch (...) {
                r.failed = true;
                return false;
            }
            Frame out = *f;
            // synthesiser reaches frame's F0 at frame's end
            double t = double(r.index + 1 - r.lead) * r.frame;
            double hz = r.curve->hz_at(std::clamp(t, 0.0, r.curve->total())) - r.offset_hz;
            double code = 256.0 * std::log2(std::max(hz, 20.0) / 25.0) + r.carry;
            long whole = std::lround(code);
            r.carry = code - double(whole);
            out.F0 = int16_t(std::clamp(whole, 1L, 0x7FFL));
            // threshold as synth computes it, 0.14 + 0.06 (F0 / speaking F0)^2 kPa against 0.96
            double ratio = r.base_hz > 0 ? Frame_PitchToHz(out.F0) / r.base_hz : 1.0;
            double pth = (0.14 + 0.06 * ratio * ratio) / 0.96;
            out.Drive = uint8_t(std::clamp(std::lround(100.0 * kPthMultiple * pth), 1L, 255L));
            out.DriveRef = out.Drive;
            Synthesizer_SynthesizeFrame(r.synth, out, r.pcm->data(), int32_t(at));
            ++r.index;
            return true;
        };
        auto renderer = std::make_unique<SpeechRendererState>();
        SpeechRenderer_Init(renderer.get(), &voice_);
        SpeechRenderer_RenderStreaming(renderer.get(), &plan.p, on_frame, &r);
        if (r.failed) throw std::bad_alloc();

        std::vector<float> wide(pcm.begin(), pcm.end());
        std::vector<float> samples = resample_to_output(wide, kEngineRate);
        // to +-1 at the part's level; a phrase that would still clip is
        // brought down whole rather than cut off
        double gain = phrase.level * kVoices[v_].gain * kOutputCut / 32768.0, peak = 0.0;
        for (float &s : samples) {
            s = float(s * gain);
            peak = std::max(peak, double(std::fabs(s)));
        }
        if (peak > 0.999) {
            float k = float(0.999 / peak);
            for (float &s : samples) s *= k;
        }
        sung.samples = std::move(samples);
        sung.starts_before = lead * frame;
        return sung;
    }

private:
    // A token as SharpVox's singing notation makes one: the first of the
    // clause begins its word; the length is set on the plan afterwards.
    static PhonemeToken token(int16_t phon, bool first, uint8_t breath) {
        PhonemeToken t{};
        t.Phon = phon;
        t.Ctrl = kSingingPhon | kSingingDuration;
        if (first) t.Ctrl |= kWord_Start | kContent_Word;
        t.Aspiration = breath;
        return t;
    }

    // The synthesiser set up for the voice, as SharpVox's TtsEngine sets it up
    // (ResetSynthVoice), with no offset to the pitch: the curve has it.
    void set_up(SynthesizerState *s) const {
        const VoiceData &v = voice_;
        auto hz = [](int f) { return int16_t(std::clamp(f, 100, 8000)); };
        int lo = v.LarynxOffset;
        float ts = v.TractScale > 0 ? v.TractScale : 1.0f;
        Synthesizer_SetVoice(s, v.NGain, true, hz(v.F4Freq + lo), v.F4BW, hz(v.F5Freq + lo), v.F5BW,
                             hz(int(3650 * ts) + lo), 150, hz(int(4200 * ts) + lo), 400, hz(int(6800 * ts) + lo),
                             1000, v.NasalBase, v.NasalBW, v.AGain, v.ACycle);
        s->Jitter = v.Jitter;
        s->Shimmer = v.Shimmer;
        s->Diplophonia = v.Diplophonia;
        s->FryAmount = v.FryAmount;
        s->SubglottalAmt = v.SubglottalAmt;
        s->BreathAmt = v.BreathAmt;
        s->IdentityProfile = v.IdentityProfile;
        Synthesizer_OpenQuotient_set(s, v.OpenQuotient);
        s->OQStressLink = v.OQStressLink;
        s->OQF0Link = v.OQF0Link;
        s->BasePitchHz = v.PitchHz;
        s->LarynxOffset = int16_t(lo);
        s->PharyngealAmt = v.PharyngealAmt;
        s->PitchOffsetHz = 0;
        s->LipRounding = v.LipRounding;
        Synthesizer_ComputeGlotWave(s, v.VGain);
    }

    int v_;
    VoiceData voice_;
};

class SharpVoxFamily : public Family {
public:
    std::string name() const override { return "SharpVox"; }

    std::vector<VoiceEntry> voices() override {
        std::vector<VoiceEntry> out;
        for (int i = 0; i < kVoiceCount; ++i)
            out.push_back({kSharpVoxBase + i, std::string("SharpVox ") + kVoices[i].name});
        return out;
    }

    bool available(std::string *) override { return true; }

    std::unique_ptr<Singer> singer(int voice_id, std::string *err) override {
        int v = voice_id - kSharpVoxBase;
        if (v < 0 || v >= kVoiceCount) {
            if (err) *err = "There is no SharpVox voice number " + std::to_string(voice_id) + ".";
            return nullptr;
        }
        return std::make_unique<SharpVoxSinger>(v);
    }
};

}  // namespace

std::unique_ptr<Family> make_sharpvox_family() { return std::make_unique<SharpVoxFamily>(); }

//: Not part of family.h: the self-check the engine's test program runs. Every
//: VocalWriter phoneme has a row in the table and every row is one of
//: VocalWriter's. Returns an empty string, or what is wrong.
std::string sharpvox_self_check() {
    std::string bad;
    for (const PhonemeInfo &p : phonemes())
        if (!find_map(p.symbol)) bad += std::string("no SharpVox phoneme for ") + p.symbol + "; ";
    for (const PhoneMap &m : kPhoneMap)
        if (!phoneme(m.vw)) bad += std::string(m.vw) + " is not a VocalWriter phoneme; ";
    if (sizeof kPhoneMap / sizeof kPhoneMap[0] != phonemes().size())
        bad += "the table has " + std::to_string(sizeof kPhoneMap / sizeof kPhoneMap[0]) + " rows for " +
               std::to_string(phonemes().size()) + " phonemes; ";
    return bad;
}

}  // namespace svs
