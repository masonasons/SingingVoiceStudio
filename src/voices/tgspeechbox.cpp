// tgspeechbox.cpp -- TGSpeechBox's voices, singing.
//
// TGSpeechBox is Tamas Geczy's formant synthesiser, grown out of NV Access's
// NV Speech Player. It comes in two halves: a front end, which turns phonemes
// into the synthesiser's frames by the rules of a language's pack, and the
// synthesiser, which glides from one frame to the next a sample at a time.
// The US English pack is compiled in (cmake/engines/tgspeechbox.cmake), so it
// needs no data.
//
// A run of notes between two rests is written in the pack's own phonemes, a
// note to a word with its stress on the vowel it is held on, and the front end
// makes tokens of it: a token is a phoneme, or the closure before a stop or the
// breath after it, with the formants it starts on and moves to, its loudness
// and how long it takes to fade in, all shaped by the sounds either side.
// Their lengths are then the studio's. The held vowel takes what its note has
// left, a diphthong staying on its first vowel and gliding to its second at the
// speed it is spoken at; a stop keeps its burst and its breath, and its closure
// takes the rest. The front end writes the frames of those tokens, and the
// synthesiser plays them at the studio's rate.
//
// The pack's melody is for speech, and none of it is used. The frames reach the
// synthesiser through a frame manager of ours round its own (Tuned), which
// gives every sample its pitch from the studio's curve.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#if defined(__SSE2__)
#include <xmmintrin.h>
#endif

#include "frame.h"
#include "speechWaveGenerator.h"

#include "ipa_engine.h"
#include "pack.h"
#include "utf8.h"
#include "voice_profile.h"

#include "core/phonology.h"
#include "voices/family.h"
#include "voices/pitch.h"

namespace svs {

namespace {

namespace tgsb = nvsp_frontend;
using tgsb::Token;

using Frame = speechPlayer_frame_t;
using FrameEx = speechPlayer_frameEx_t;
static_assert(sizeof(Frame) == sizeof(nvspFrontend_Frame) && sizeof(FrameEx) == sizeof(nvspFrontend_FrameEx),
              "the front end's frames are the synthesiser's");

//: how far the synthesiser's sound lags its frames: its limiter looks 5 ms
//: ahead
constexpr size_t kLag = size_t(0.005 * kSampleRate);
//: The frames are played this much quieter than the pack has them, so that a
//: loud vowel stays under the limiter and the 16 bits it comes out in; the
//: voices' gains give it back.
constexpr double kQuiet = 0.25;
//: how long a sound takes to fade into a rest, in milliseconds
constexpr double kRelease = 40;
//: how long a closure we put in takes to fade in, as the pack's do
constexpr double kClosureFade = 4;
//: The rate the front end is told it speaks at, 1 being its own, a screen
//: reader's. Sounds whose lengths are not the studio's (a glide, a stop's
//: breath, the fade from one sound to the next) keep what it gives them, and at
//: 1 they are too brisk for a song.
constexpr double kPace = 0.6;
//: how much of a held phoneme the sounds after its vowel take (the r of
//: "star", the l of "bottle"), up to twice their own length; and the most of it
//: they and the one before it (the y of "mute") take between them
constexpr double kTailShare = 0.3, kOthersShare = 0.4;
//: how much of a CH or a JH is its noise, the rest being the closure before it
constexpr double kNoiseShare = 0.5;
//: how long a flap is, in milliseconds. The studio gives it longer, as
//: VocalWriter's is; the sound before it lasts until it starts.
constexpr double kFlap = 24;
//: the shortest frame played, in samples; a shorter one's time goes to the next
constexpr long kShortest = 8;
//: how many samples apart the curve is read, the pitch going straight from one
//: reading to the next: a third of a millisecond
constexpr size_t kCurveStep = 16;
//: the pitch the front end is told it speaks at, in hertz, which its shortest
//: fades go by, two periods of it
constexpr double kSpokenPitch = 110;

//: A voice: one of the two profiles in TGSpeechBox's pack, or its plain voice
//: reshaped as its own programs do (tools/tgsbRender.cpp). The multipliers are
//: of the frame's values; 0 leaves one alone.
struct Voice {
    const char *name;
    const char *profile;   //: the pack's, or null
    double gain;
    double cf[6], cb[6], pb[6], pf[6], pa[6];
    double frication, bypass, turbulence, nasal_pole;
    double upper[3];       //: the top three formants themselves, in hertz
    double closed;         //: how much of a cycle the glottis is closed for
    bool whisper;
};

// The voices are evened out as the other engines' are: each was sung through
// ten vowels on notes across its range and scaled so that its median peak
// is 0.5 (tgspeechbox_sing_test --levels).
const Voice kVoices[] = {
    {"Adam", nullptr, 2.65, {}, {1.3}, {}, {}, {0, 0, 0, 0, 0, 1.3}, 0.85, 0, 0, 0, {}, 0, false},
    {"Benjamin", nullptr, 2.66, {1.01, 1.02}, {1.3}, {}, {}, {0, 0, 0, 0, 0, 1.3}, 0.7, 0, 0, 0.9,
     {3770, 4100, 5000}, 0, false},
    {"Caleb", nullptr, 11.3, {}, {}, {}, {}, {}, 0, 0, 0, 0, {}, 0, true},
    {"David", nullptr, 2.92, {0.90, 0.93, 0.95}, {}, {}, {}, {}, 0, 0, 0, 0, {}, 0, false},
    {"Robert", nullptr, 2.07, {1.02, 1.06, 1.08, 1.08, 1.10, 1.05}, {0.65, 0.68, 0.72, 0.75, 0.78, 0.80},
     {0.72, 0.75, 0.78, 0.80, 0.82, 0.85}, {0, 0, 1.06, 1.08, 1.10}, {0, 0, 1.08, 1.15, 1.20, 1.25},
     0.75, 0.70, 0.20, 0, {}, 0.30, false},
    {"Beth", "Beth", 2.65, {}, {}, {}, {}, {}, 0, 0, 0, 0, {}, 0, false},
    {"Bobby", "Bobby", 2.94, {}, {}, {}, {}, {}, 0, 0, 0, 0, {}, 0, false},
};
constexpr int kVoiceCount = int(sizeof kVoices / sizeof kVoices[0]);

// VocalWriter's fifty-seven phonemes in the US English pack's, with spaces
// between them where one is several. They are the ones the pack's own spelling
// rules end up with for American English, which are not run here: the vowel of
// "boot" fronted, the r after a vowel the retroflex one, "bear" with a short
// schwa before its r. A syllabic l is the vowel of "book" and a dark l; the
// flaps of "better" and "greater" are its flap.
struct PhoneMap {
    const char *vw;
    const char *ipa;
    //: which of them a held note is held on
    int held;
};
const PhoneMap kPhoneMap[] = {
    {"IY", "iː", 0},   {"IH", "ɪ", 0},   {"EH", "ɛ", 0},   {"AE", "æ", 0},     {"AA", "ɑː", 0},
    {"UX", "ʌ", 0},    {"AO", "ᴐː", 0},  {"UH", "ʊ̞", 0},   {"AX", "ə", 0},     {"ER", "ɝː", 0},
    {"EY", "e ɪ", 0},  {"AY", "ɑ ɪ", 0}, {"OY", "ᴐ ɪ", 0}, {"AW", "ä ʊ̞", 0},   {"OW", "ᵒ ʊ̞", 0},
    {"UW", "ᵿː", 0},   {"YU", "j ᵿː", 1}, {"IR", "ɪ ɻ", 0}, {"XR", "ɛ ᵊ ɻ", 0}, {"AR", "ʌ ɻ", 0},
    {"OR", "ᴐː ɻ", 0}, {"UR", "ʊ̞ ɻ", 0}, {"IX", "ᵻ", 0},   {"%", "", 0},       {"RX", "ɚ", 0},
    {"LX", "ɫ", 0},    {"EL", "ʊ̞ ɫ", 0}, {"EN", "n̩", 0},   {"w", "w", 0},      {"y", "j", 0},
    {"r", "ɹ", 0},     {"l", "l", 0},    {"h", "h", 0},    {"m", "m", 0},      {"n", "n", 0},
    {"NG", "ŋ", 0},    {"f", "f", 0},    {"v", "v", 0},    {"TH", "θ", 0},     {"DH", "ð", 0},
    {"s", "s", 0},     {"z", "z", 0},    {"SH", "ʃ", 0},   {"ZH", "ʒ", 0},     {"p", "p", 0},
    {"b", "b", 0},     {"t", "t", 0},    {"d", "d", 0},    {"k", "k", 0},      {"g", "ɡ", 0},
    {"CH", "t͡ʃ", 0},   {"JH", "d͡ʒ", 0},  {"TX", "t", 0},   {"Q", "ɾ", 0},      {"QX", "ɾ", 0},
    {"DD", "ɾ", 0},    {"O", "ᴐː", 0},
};

const PhoneMap *find_map(const std::string &symbol) {
    std::string s = palette_alias(symbol);   // OH and DX, as VocalWriter's MIDI files spell them
    for (const PhoneMap &m : kPhoneMap)
        if (s == m.vw) return &m;
    return nullptr;
}

//: the pack, read once
struct English {
    tgsb::PackSet pack;
    std::string error;

    English() {
        if (!tgsb::loadPackSet("tgspeechbox", "en-us", pack, error, "")) {
            if (error.empty()) error = "unreadable";
            return;
        }
        error.clear();
        tgsb::LanguagePack &l = pack.lang;
        // The phonemes are written as the pack's spelling rules would leave
        // them, and what is written is sung: a t between two vowels is a t.
        l.preReplacements.clear();
        l.replacements.clear();
        auto &rules = l.allophoneRules;
        rules.erase(std::remove_if(rules.begin(), rules.end(),
                                   [](const tgsb::AllophoneRule &r) {
                                       return r.action != "scale" && r.action != "shift";
                                   }),
                    rules.end());
        // A note is not a word of a sentence: no dip in loudness where one
        // starts, no fall over a phrase or a vowel, nothing added at its end.
        l.wordBoundaryDipMs = 0;
        l.amplitudeContourStressedFallDb = l.amplitudeContourUnstressedFallDb = 0;
        l.amplitudeContourUnstressedLevelDb = l.amplitudeContourDeclinationDb = 0;
        l.amplitudeContourFinalLevelDb = l.amplitudeContourFinalFallDb = 0;
        l.singleWordTuningEnabled = false;
        l.clauseFinalHoldMs = l.clauseFinalFadeMs = 0;
        l.stressedVowelHiatusGapMs = 0;
    }
};

const English &english() {
    static const English e;
    return e;
}

const tgsb::PhonemeDef *phoneme_def(const std::u32string &key) {
    const auto &all = english().pack.phonemes;
    auto it = all.find(key);
    return it == all.end() ? nullptr : &it->second;
}

//: a phoneme's, one to each of the pack's
std::vector<std::u32string> units_of(const PhoneMap &m) {
    std::vector<std::u32string> out;
    std::u32string one;
    for (char32_t c : tgsb::utf8ToU32(m.ipa) + U" ") {
        if (c != U' ') {
            one += c;
        } else if (!one.empty()) {
            out.push_back(one);
            one.clear();
        }
    }
    return out;
}

//: without its length mark, as the pack's phonemes are kept
std::u32string key_of(std::u32string s) {
    s.erase(std::remove(s.begin(), s.end(), U'\u02D0'), s.end());
    return s;
}

bool is_vowel(const std::u32string &unit) {
    const tgsb::PhonemeDef *d = phoneme_def(key_of(unit));
    return d && (d->flags & tgsb::kIsVowel);
}

//: One of VocalWriter's phonemes, from `start` to `end` in seconds from the
//: phrase's start. `held` is the note's held one.
struct Group {
    const PhoneMap *map;
    double start = 0, end = 0;
    bool held = false;
};

//: the notes between two rests, each with its groups in order
using Run = std::vector<std::vector<Group>>;

//: one of the pack's phonemes as written, and the group it is part of
struct Unit {
    std::u32string key;
    size_t group;
    bool held;
};

//: A token laid out on the phrase's time.
struct Sound {
    Token token;
    double start = 0;
    //: how much longer its first frame lasts than the front end makes it: the
    //: vowel a diphthong is held on; and its last frame, before a flap
    double hold = 0, tail = 0;
};

//: A frame to play, up to `until` seconds into the phrase.
struct Step {
    Frame frame;
    FrameEx ex;
    bool silent;
    double until, fade_ms;
};

bool is(const Token &t, unsigned flags) { return t.def && (t.def->flags & flags) != 0; }
//: a closure, or the silence between two sounds
bool is_gap(const Token &t) { return !t.def || t.silence || t.preStopGap || t.vowelHiatusGap; }
bool is_stop(const Token &t) { return !is_gap(t) && is(t, tgsb::kIsStop | tgsb::kIsAfricate); }

//: The synthesiser's frames with the studio's pitch, a sample at a time.
class Tuned : public FrameManager {
public:
    Tuned(FrameManager &own, const PitchCurve &curve) : own_(own), curve_(curve) {}

    void queueFrame(Frame *f, unsigned int n, unsigned int fade, int index, bool purge) override {
        own_.queueFrame(f, n, fade, index, purge);
    }
    void queueFrameEx(Frame *f, const FrameEx *ex, unsigned int size, unsigned int n, unsigned int fade, int index,
                      bool purge) override {
        own_.queueFrameEx(f, ex, size, n, fade, index, purge);
    }
    const Frame *const getCurrentFrameWithEx(const FrameEx **ex) override {
        const Frame *f = own_.getCurrentFrameWithEx(ex);
        size_t into = at_ % kCurveStep;
        if (into == 0) {
            from_ = at_ ? to_ : hz(0);
            to_ = hz(at_ + kCurveStep);
        }
        ++at_;
        if (!f) return nullptr;
        now_ = *f;
        now_.voicePitch = now_.endVoicePitch = from_ + (to_ - from_) * double(into) / double(kCurveStep);
        now_.vibratoPitchOffset = 0;
        return &now_;
    }
    const int getLastIndex() override { return own_.getLastIndex(); }
    bool checkAndClearPurgeFlag() override { return own_.checkAndClearPurgeFlag(); }

private:
    double hz(size_t at) const { return curve_.hz_at(std::min(double(at) / kSampleRate, curve_.total())); }

    FrameManager &own_;
    const PitchCurve &curve_;
    Frame now_{};
    size_t at_ = 0;
    double from_ = 0, to_ = 0;
};

//: While one of these is there, the processor takes a number too small for its
//: full precision for zero. The resonators for noise ring down to such numbers
//: through every held vowel, and working them out takes half the time.
class TinyIsZero {
public:
#if defined(__SSE2__)
    TinyIsZero() : was_(_mm_getcsr()) { _mm_setcsr(was_ | 0x8040); }
    ~TinyIsZero() { _mm_setcsr(was_); }

private:
    unsigned was_;
#elif defined(__aarch64__)
    TinyIsZero() {
        __asm__ __volatile__("mrs %0, fpcr" : "=r"(was_));
        __asm__ __volatile__("msr fpcr, %0" : : "r"(was_ | (1ull << 24)));
    }
    ~TinyIsZero() { __asm__ __volatile__("msr fpcr, %0" : : "r"(was_)); }

private:
    unsigned long long was_;
#endif
};

class TgsbSinger : public Singer {
public:
    explicit TgsbSinger(int v) : voice_(kVoices[v]) {}

    Sung sing(const Phrase &phrase) override {
        Sung sung;
        if (phrase.notes.empty()) return sung;
        PitchCurve curve(phrase);
        std::vector<Step> steps;
        for (const Run &run : runs_of(phrase, curve)) {
            // silence up to where it starts
            silence(run.front().front().start, &steps);
            std::vector<Sound> sounds = lay_out(run, &sung.error);
            if (!sung.error.empty() || !frames_of(sounds, &steps, &sung.error)) return sung;
        }
        silence(curve.total() + 1, &steps);

        std::unique_ptr<FrameManager> own(FrameManager::create(kSampleRate));
        std::unique_ptr<SpeechWaveGenerator> synth(SpeechWaveGenerator::create(kSampleRate));
        speechPlayer_voicingTone_t tone = voicing();
        synth->setVoicingTone(&tone);
        Tuned tuned(*own, curve);
        synth->setFrameManager(&tuned);
        // A frame lasts a sample longer than it is asked to, and one that fades
        // in for all of its length another again.
        long at = 0;
        for (Step &s : steps) {
            long until = std::lround(s.until * kSampleRate), n = until - at;
            if (n < kShortest) continue;
            long fade = std::clamp(std::lround(s.fade_ms / 1000 * kSampleRate), 1L, n - 2);
            own->queueFrameEx(s.silent ? nullptr : &s.frame, s.silent ? nullptr : &s.ex, sizeof s.ex,
                              unsigned(n - 1), unsigned(fade), -1, false);
            at = until;
        }
        size_t total = size_t(std::lround(curve.total() * kSampleRate));
        std::vector<sample> pcm(total + kLag);
        {
            TinyIsZero quick;
            synth->generate(unsigned(pcm.size()), pcm.data());
        }

        // to +-1 at the part's level; a phrase that would still clip is
        // brought down whole rather than cut off
        double gain = phrase.level * voice_.gain / 32768.0, peak = 0;
        sung.samples.resize(total);
        for (size_t i = 0; i < total; ++i) {
            sung.samples[i] = float(pcm[i + kLag].value * gain);
            peak = std::max(peak, double(std::fabs(sung.samples[i])));
        }
        if (peak > 0.999) {
            float k = float(0.999 / peak);
            for (float &s : sung.samples) s *= k;
        }
        return sung;
    }

private:
    static void silence(double until, std::vector<Step> *steps) {
        Step s{};
        s.silent = true;
        s.until = until;
        s.fade_ms = kRelease;
        steps->push_back(s);
    }

    static std::vector<Run> runs_of(const Phrase &phrase, const PitchCurve &curve) {
        std::vector<Run> runs(1);
        for (size_t i = 0; i < phrase.notes.size(); ++i) {
            const SungNote &n = phrase.notes[i];
            std::vector<Group> word;
            int held = held_phoneme(n.phonemes);
            double at = curve.note_start(i);
            for (size_t k = 0; k < n.phonemes.size(); ++k) {
                Group g;
                g.map = find_map(n.phonemes[k]);
                g.start = at;
                g.end = at += (k < n.durations_ms.size() ? n.durations_ms[k] : 0.0) / 1000.0;
                g.held = int(k) == held;
                if (g.map && *g.map->ipa) word.push_back(g);
            }
            if (!word.empty()) runs.back().push_back(word);
            else if (!runs.back().empty()) runs.emplace_back();   // a rest
        }
        if (runs.back().empty()) runs.pop_back();
        return runs;
    }

    // A run as the front end's tokens, with the studio's lengths.
    static std::vector<Sound> lay_out(const Run &run, std::string *error) {
        std::vector<Group> groups;
        std::vector<Unit> units;
        std::u32string text;
        for (const std::vector<Group> &word : run) {
            if (!text.empty()) text += U' ';
            // the stress goes on the vowel the note is held on, or else on its
            // first
            bool on_held = false, stressed = false, after_vowel = false;
            for (const Group &g : word) on_held |= g.held && is_vowel(units_of(*g.map)[size_t(g.map->held)]);
            for (const Group &g : word) {
                std::vector<std::u32string> mine = units_of(*g.map);
                for (size_t k = 0; k < mine.size(); ++k) {
                    bool vowel = is_vowel(mine[k]), held = g.held && int(k) == g.map->held;
                    // The front end makes a diphthong of two vowels side by
                    // side; only those of one phoneme are one.
                    if (k == 0 && vowel && after_vowel) text += U' ';
                    if (vowel && !stressed && (held || !on_held)) {
                        text += U'\u02C8';
                        stressed = true;
                    }
                    text += mine[k];
                    after_vowel = vowel;
                    units.push_back({key_of(mine[k]), groups.size(), held});
                }
                groups.push_back(g);
            }
        }

        std::vector<Token> tokens;
        std::string why;
        if (!tgsb::convertIpaToTokens(english().pack, tgsb::u32ToUtf8(text), kPace, kSpokenPitch, 0.0, '.', tokens,
                                      why)) {
            *error = "TGSpeechBox could not say a phrase: " + why;
            return {};
        }

        // Whose each token is. The sounds are the ones written, in order, with
        // the two vowels of a diphthong made one and an l made two, its start
        // and its body; a closure belongs to the stop after it and a breath to
        // the stop before.
        std::vector<std::vector<Token>> mine(groups.size());
        std::vector<int> held(groups.size(), -1);
        std::vector<Token> gaps;
        size_t u = 0, last = 0;
        bool halved = false;
        for (const Token &t : tokens) {
            if (t.postStopAspiration) {
                mine[last].push_back(t);
                continue;
            }
            if (is_gap(t)) {
                gaps.push_back(t);
                continue;
            }
            if (halved && t.def->key == units[u - 1].key && !t.wordStart) {
                halved = false;
                if (units[u - 1].held) held[last] = int(mine[last].size());
                mine[last].push_back(t);
                continue;
            }
            if (u >= units.size() || t.def->key != units[u].key) {
                u = units.size() + 1;
                break;
            }
            halved = t.def->key == U"l" || t.def->key == U"\u026B";
            last = units[u].group;
            for (Token &g : gaps) {
                if (!g.def) g.def = t.def;   // so that its frames can be told apart
                mine[last].push_back(g);
            }
            gaps.clear();
            if (units[u].held) held[last] = int(mine[last].size());
            mine[last].push_back(t);
            u += t.isDiphthongGlide ? 2 : 1;
        }
        std::vector<Sound> sounds;
        if (u != units.size()) {
            *error = "TGSpeechBox lost its place in a phrase";
            return sounds;
        }
        for (size_t g = 0; g < groups.size(); ++g) place(groups[g], mine[g], held[g], &sounds);
        return sounds;
    }

    // A group's time over its tokens, `held` the one a held note is held on.
    static void place(const Group &g, std::vector<Token> tokens, int held, std::vector<Sound> *sounds) {
        double T = (g.end - g.start) * 1000, own = 0, extra = 0, at = g.start;
        size_t stop = tokens.size();
        for (size_t i = 0; i < tokens.size(); ++i) {
            own += tokens[i].durationMs;
            if (is_stop(tokens[i])) stop = i;
        }
        if (held >= 0 && stop == tokens.size()) {
            Token &v = tokens[size_t(held)];
            double after = 0, others = 0;
            for (size_t i = size_t(held) + 1; i < tokens.size(); ++i) after += tokens[i].durationMs;
            double longer = after > 0 ? std::clamp(kTailShare * T / after, 1.0, 2.0) : 1;
            for (size_t i = 0; i < tokens.size(); ++i) {
                if (int(i) > held) tokens[i].durationMs *= longer;
                if (int(i) != held) others += tokens[i].durationMs;
            }
            double k = others > kOthersShare * T ? kOthersShare * T / others : 1;
            for (size_t i = 0; i < tokens.size(); ++i)
                if (int(i) != held) tokens[i].durationMs *= k;
            double room = T - others * k;
            if (v.isDiphthongGlide && room > v.durationMs) extra = room - v.durationMs;
            else v.durationMs = room;
            v.endVoiceAmplitudeScale = -1;   // a long m keeps its loudness
        } else if (tokens.size() == 1 && is(tokens[0], tgsb::kIsTap) && T > kFlap && !sounds->empty()) {
            sounds->back().tail = (T - kFlap) / 1000;
            at += sounds->back().tail;
            tokens[0].durationMs = kFlap;
        } else if (stop < tokens.size() && T > own) {
            if (is(tokens[stop], tgsb::kIsAfricate)) {
                double noise = std::max(tokens[stop].durationMs, kNoiseShare * T);
                own += std::min(noise, T) - tokens[stop].durationMs;
                tokens[stop].durationMs = std::min(noise, T);
            }
            if (stop == 0) {
                Token gap;
                gap.def = tokens[0].def;
                gap.silence = gap.preStopGap = true;
                gap.voicedClosure = is(tokens[0], tgsb::kIsVoiced);
                gap.fadeMs = kClosureFade;
                tokens.insert(tokens.begin(), gap);
            }
            tokens.front().durationMs = std::max(0.0, tokens.front().durationMs + T - own);
        } else if (own > 0) {
            for (Token &t : tokens) t.durationMs *= T / own;
        }
        for (size_t i = 0; i < tokens.size(); ++i) {
            Sound s;
            s.token = tokens[i];
            s.start = at;
            s.hold = int(i) == held ? extra / 1000 : 0;
            at += s.token.durationMs / 1000 + s.hold;
            sounds->push_back(s);
        }
    }

    // The frames the front end makes of the tokens, in the voice's shape.
    bool frames_of(const std::vector<Sound> &sounds, std::vector<Step> *steps, std::string *error) const {
        const tgsb::PackSet &pack = english().pack;
        std::vector<Token> tokens;
        for (const Sound &s : sounds) {
            tokens.push_back(s.token);
            Token &t = tokens.back();
            if (!voice_.profile || is_gap(t)) continue;
            tgsb::getVoiceProfileTargetScales(t.field, t.setMask, t.def, pack.voiceProfiles.get(), voice_.profile,
                                              t.profileCfMul, t.profilePfMul, t.profileCbMul, t.profilePbMul);
            tgsb::applyVoiceProfileToFields(t.field, t.setMask, t.def, pack.voiceProfiles.get(), voice_.profile);
        }
        struct Made {
            Step step;
            double ms;
        };
        std::vector<Made> made;
        std::vector<tgsb_data::FrameTraceEntry> trace;
        tgsb::TrajectoryState state;
        nvspFrontend_FrameEx plain;
        std::memcpy(&plain, &speechPlayer_frameEx_defaults, sizeof plain);
        plain.sharpness = 1;
        tgsb::emitFramesEx(
            pack, tokens, -1, kPace, plain, &state,
            [](void *user, const nvspFrontend_Frame *f, const nvspFrontend_FrameEx *ex, double ms, double fade, int) {
                Made m{};
                m.step.silent = !f;
                m.step.ex = speechPlayer_frameEx_defaults;
                if (f) std::memcpy(&m.step.frame, f, sizeof m.step.frame);
                if (ex) std::memcpy(&m.step.ex, ex, sizeof m.step.ex);
                m.step.fade_ms = fade;
                m.ms = ms;
                static_cast<std::vector<Made> *>(user)->push_back(m);
            },
            &made, &trace);
        if (trace.size() != sounds.size()) {
            *error = "TGSpeechBox lost its place in a phrase";
            return false;
        }
        for (size_t i = 0; i < sounds.size(); ++i) {
            size_t a = size_t(trace[i].frameIndex);
            size_t b = i + 1 < sounds.size() ? size_t(trace[i + 1].frameIndex) : made.size();
            double all = 0, at = sounds[i].start + sounds[i].hold;
            for (size_t k = a; k < b; ++k) all += made[k].ms;
            for (size_t k = a; k < b; ++k) {
                if (all > 0) at += made[k].ms / all * sounds[i].token.durationMs / 1000;
                if (k + 1 == b) at += sounds[i].tail;
                made[k].step.until = at;
                shape(&made[k].step);
                steps->push_back(made[k].step);
            }
        }
        return true;
    }

    // A frame in the voice's shape. Each kind of value is six in a row in it.
    void shape(Step *s) const {
        Frame &f = s->frame;
        auto by = [](double *v, const double *k, int n) {
            for (int i = 0; i < n; ++i)
                if (k[i] > 0) v[i] *= k[i];
        };
        by(&f.cf1, voice_.cf, 6);
        by(&f.cb1, voice_.cb, 6);
        by(&f.pf1, voice_.pf, 6);
        by(&f.pb1, voice_.pb, 6);
        by(&f.pa1, voice_.pa, 6);
        // and the formants it moves to
        by(&s->ex.endCf1, voice_.cf, 3);
        by(&s->ex.endPf1, voice_.pf, 3);
        by(&f.fricationAmplitude, &voice_.frication, 1);
        by(&f.parallelBypass, &voice_.bypass, 1);
        by(&f.voiceTurbulenceAmplitude, &voice_.turbulence, 1);
        by(&f.cfNP, &voice_.nasal_pole, 1);
        if (voice_.upper[0] > 0) {
            f.cf4 = voice_.upper[0];
            f.cf5 = voice_.upper[1];
            f.cf6 = voice_.upper[2];
        }
        if (voice_.closed > 0) f.glottalOpenQuotient = voice_.closed;
        if (voice_.whisper) {
            f.voiceAmplitude = 0;
            f.aspirationAmplitude = 1;
        }
        f.outputGain *= kQuiet;
    }

    // The voice source: the synthesiser's own, with what a profile changes.
    speechPlayer_voicingTone_t voicing() const {
        speechPlayer_voicingTone_t tone = speechPlayer_getDefaultVoicingTone();
        tone.cascadeBwScale = 1;
        const auto *set = english().pack.voiceProfiles.get();
        const tgsb::VoiceProfile *p = voice_.profile && set ? set->getProfile(voice_.profile) : nullptr;
        if (!p || !p->hasVoicingTone) return tone;
        tone.highShelfGainDb = 5.5;   // the front end's, for a profile that leaves it out
        const tgsb::VoicingTone &v = p->voicingTone;
        if (v.voicingPeakPos_set) tone.voicingPeakPos = v.voicingPeakPos;
        if (v.voicedPreEmphA_set) tone.voicedPreEmphA = v.voicedPreEmphA;
        if (v.voicedPreEmphMix_set) tone.voicedPreEmphMix = v.voicedPreEmphMix;
        if (v.highShelfGainDb_set) tone.highShelfGainDb = v.highShelfGainDb;
        if (v.highShelfFcHz_set) tone.highShelfFcHz = v.highShelfFcHz;
        if (v.highShelfQ_set) tone.highShelfQ = v.highShelfQ;
        if (v.voicedTiltDbPerOct_set) tone.voicedTiltDbPerOct = v.voicedTiltDbPerOct;
        if (v.noiseGlottalModDepth_set) tone.noiseGlottalModDepth = v.noiseGlottalModDepth;
        if (v.pitchSyncF1DeltaHz_set) tone.pitchSyncF1DeltaHz = v.pitchSyncF1DeltaHz;
        if (v.pitchSyncB1DeltaHz_set) tone.pitchSyncB1DeltaHz = v.pitchSyncB1DeltaHz;
        if (v.speedQuotient_set) tone.speedQuotient = v.speedQuotient;
        if (v.aspirationTiltDbPerOct_set) tone.aspirationTiltDbPerOct = v.aspirationTiltDbPerOct;
        if (v.cascadeBwScale_set) tone.cascadeBwScale = v.cascadeBwScale;
        if (v.nasalBwScale_set) tone.nasalBwScale = v.nasalBwScale;
        if (v.f4FreqScale_set) tone.f4FreqScale = v.f4FreqScale;
        if (v.nasalGainScale_set) tone.nasalGainScale = v.nasalGainScale;
        return tone;
    }

    const Voice &voice_;
};

class TgsbFamily : public Family {
public:
    std::string name() const override { return "TGSpeechBox"; }

    std::vector<VoiceEntry> voices() override {
        std::vector<VoiceEntry> out;
        for (int i = 0; i < kVoiceCount; ++i)
            out.push_back({kTgSpeechBoxBase + i, std::string("TGSpeechBox ") + kVoices[i].name});
        return out;
    }

    bool available(std::string *) override { return true; }
    bool sings_at_once() const override { return true; }

    std::unique_ptr<Singer> singer(int voice_id, std::string *err) override {
        int v = voice_id - kTgSpeechBoxBase;
        if (v < 0 || v >= kVoiceCount) {
            if (err) *err = "There is no TGSpeechBox voice number " + std::to_string(voice_id) + ".";
            return nullptr;
        }
        if (!english().error.empty()) {
            if (err) *err = "TGSpeechBox's English could not be read: " + english().error;
            return nullptr;
        }
        return std::make_unique<TgsbSinger>(v);
    }
};

}  // namespace

std::unique_ptr<Family> make_tgspeechbox_family() { return std::make_unique<TgsbFamily>(); }

//: Not part of family.h: the self-check the engine's test program runs. The
//: pack can be read, every VocalWriter phoneme has a row in the table, every
//: row is one of VocalWriter's, and every phoneme it names is one of the
//: pack's. Returns an empty string, or what is wrong.
std::string tgspeechbox_self_check() {
    std::string bad = english().error;
    for (const PhonemeInfo &p : phonemes())
        if (!find_map(p.symbol)) bad += std::string("no TGSpeechBox phoneme for ") + p.symbol + "; ";
    for (const PhoneMap &m : kPhoneMap) {
        if (!phoneme(m.vw)) bad += std::string(m.vw) + " is not a VocalWriter phoneme; ";
        for (const std::u32string &u : units_of(m))
            if (!phoneme_def(key_of(u)))
                bad += std::string(m.vw) + "'s " + tgsb::u32ToUtf8(u) + " is not in the pack; ";
    }
    if (sizeof kPhoneMap / sizeof kPhoneMap[0] != phonemes().size())
        bad += "the table has " + std::to_string(sizeof kPhoneMap / sizeof kPhoneMap[0]) + " rows for " +
               std::to_string(phonemes().size()) + " phonemes; ";
    return bad;
}

}  // namespace svs
