// midifile.h -- a minimal Standard MIDI File reader.
//
// Enough for importing: notes with their text, the tempo, the time signature,
// pitch bend and the bend range set by RPN 0. VocalWriter's own exports write
// each note's word as a Text event and the phonemes it derived as a Lyric
// event beside it; everyone else writes the sung word in the Lyric event,
// which is what that event is for. Both are read.
//
// A track that plays on several channels, as a type 0 file's one track does,
// is read as a track for each channel, and its lyrics go to the channels they
// are sung on: one, or several taking turns, a verse each or a line each.
// Yamaha's XF files keep theirs in a chunk of their own, which is read too.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace svs {

//: The controllers that carry VocalWriter's own controls in a MIDI file, as
//: Singing Voice Studio writes and reads them (VocalWriter's export left them
//: out): numbers MIDI leaves undefined, so no other file sets them by chance.
//: The chorus is 14 bits about 8192 on kChorusCC and its LSB, kChorusCC + 32;
//: the detune, likewise 14 bits, is RPN 1, the fine tuning.
struct MidiControl {
    const char *key;
    int cc;
};
const MidiControl kMidiControls[] = {
    {"color", 102},     {"noise", 103},      {"breath", 104},     {"vibrato", 105},
    {"vibrato_rate", 106}, {"portamento", 107}, {"lead_pitch", 108},
};
const int kChorusCC = 20;

struct MidiNote {
    long tick = 0;
    int pitch = 60;
    int velocity = 64;
    long duration = 0;
    std::string text;       // the word
    std::string phonemes;   // VocalWriter's spelling of it, case carrying length
};

struct MidiTrack {
    std::string name;
    std::vector<MidiNote> notes;
    std::vector<std::pair<long, long>> tempos;        // (tick, microseconds a beat)
    std::vector<std::pair<long, int>> bends;          // (tick, -8192..8191)
    std::vector<std::pair<long, int>> bend_range;     // (tick, semitones)
    std::vector<std::pair<long, int>> programs;
    std::vector<std::pair<long, int>> mods;           // (tick, CC 1, the mod wheel)
    //: CC 7, CC 11, CC 64 and CC 10
    std::vector<std::pair<long, int>> volumes, expressions, sustains, pans;
    //: VocalWriter's controls (kMidiControls, the chorus and the detune), by
    //: their keys in kNoteControls, each value as a note's control holds it
    std::map<std::string, std::vector<std::pair<long, int>>> controls;
    //: the channel it plays on, 0-15 (9 is the drums), or -1
    int channel = -1;
    struct TimeSig {
        long tick;
        int num;
        int den;
    };
    std::vector<TimeSig> time_sigs;
};

//: How a track's lyrics fall on the notes of the channels singing them.
struct LyricSpread {
    //: the syllables of the song, the title before its first note left out
    int syllables = 0;
    //: how many of them fall outside the notes of every channel singing
    int outside = 0;
    //: of those, how many each other channel that could sing them has a
    //: note starting on, and those with any, the likeliest to sing them
    //: first: those with a syllable on most of their notes
    std::map<int, int> taken;
    std::vector<int> likeliest;
    //: Whether so much is outside that another channel seems to sing it: a
    //: tenth of the syllables, and no fewer than kFewSyllables. A word or
    //: two sung where the melody rests is not that.
    bool more() const;
};
const int kFewSyllables = 8;

struct MidiFile {
    int format = 0;
    int division = 480;
    std::vector<MidiTrack> tracks;
    //: In a type 0 file whose lyrics could be sung on more than one channel,
    //: those channels (the drums left out) and the one most syllables fall
    //: on; empty when there is nothing to choose.
    std::vector<int> lyric_channels;
    int likely_lyric_channel = -1;
    //: and the channels that sing them, in order, and how the lyrics fall
    //: on their notes
    std::vector<int> lyric_singers;
    //: the ones of them an XF file's lyrics header names as the melody
    std::vector<int> lyric_melody;
    LyricSpread lyrics;
};

//: Throws std::runtime_error. `lyrics_on`: the channels a type 0 file's
//: lyrics go to, in order, each one of its lyric_channels; none for the
//: likely ones. A syllable goes to each of them with a note starting on it,
//: else to the first holding a note through it, else to the one singing
//: the nearest syllable.
MidiFile read_midi(const std::string &path, const std::vector<int> &lyrics_on = {});

//: Whether `next` sounds in the chord `first` opens: it starts with it, or
//: within a 32nd note of it while it still sounds, as a chord played in by
//: hand is spread; a note held a little into the next, legato, is not.
bool in_chord(const MidiNote &first, const MidiNote &next, double div);

//: Split VocalWriter's phoneme string: every uppercase symbol is two letters,
//: every lowercase one is one, so "swIYt" is s w IY t; "_" is a rest.
std::vector<std::string> split_phonemes(const std::string &s);

}  // namespace svs
