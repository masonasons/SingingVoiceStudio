# Singing Voice Studio

VocalWriter Studio rebuilt in C++ and wxWidgets for Windows and macOS, with more singers in it. It builds on Linux too, though there is no Linux release. The window, the menus, the keys, the dialogs, the messages and the project files are derived from VocalWriter Studio. What is new is that a track can be sung by any of eleven synthesisers, or played by VocalWriter's own General MIDI instruments or by SoundFonts.

## The engines

| engine | voices | numbers | what it is |
|---|---|---|---|
| VocalWriter 2.0 (KAE Labs, 2005) | 87, the bank's own, by program number | 0 - 86 | the original's PowerPC code lifted into C (`engine/`, VocalWriterC) |
| DECtalk | Paul, Betty, Harry, Frank, Dennis, Kit, Ursula, Rita, Wendy | 1000 - 1008 | github.com/dectalk/dectalk, with its range of notes widened |
| SSI-263 | Standard, Deep, Bright, Child | 2000 - 2003 | the chip itself, emulated (github.com/tgeczy/ssi263-speech) |
| Microsoft | Sam, Mike, Mary, each plain, in Hall, in Stadium, in Space, Whisper, RoboSoft One to Six | 3000 - 3050 | the SAPI 5 engine rebuilt in C, with the SAPI 4 voice modes (github.com/KamiKitsune420/ms-sam-mike-mary-decomp) |
| MacinTalk | Agnes, Albert, Bad News, Bahh, Bells, Boing, Bruce, Bubbles, Cellos, Deranged, Fred, Good News, Hysterical, Junior, Kathy, Pipe Organ, Princess, Ralph, Trinoids, Vicki, Victoria, Whisper, Zarvox, from each of Mac OS X 10.4 Tiger, 10.5 Leopard, 10.6 Snow Leopard and 10.7 Lion, and Alex from 10.5 on | 4000 - 4022, 4100 - 4123, 4200 - 4223, 4300 - 4323 | Apple's own engines: on Windows run by Panthera's host (github.com/tgeczy/panthera-speech), on a Mac the system's own voices |
| Eloquence | Reed, Shelley, Bobby, Rocko, Glen, Sandy, Grandma, Grandpa | 5000 - 5007 | Eloquent Technology's formant synthesiser, later IBM's ViaVoice TTS, the voice of JAWS, its US English reimplemented in C (github.com/Mudb0y/openevv); not on macOS |
| BeSTspeech | BeSTspeech 1 to 6 | 6000 - 6005 | Berkeley Speech Technologies' diphone synthesiser of HumanWare's Keynote GOLD, its 1995 English build reimplemented in C (github.com/Mudb0y/openbst) |
| Prose 2000 | Standard, Deep, High | 7000 - 7002 | Speech Plus's text-to-speech board of 1988, its v3.4.1 firmware decompiled into C with a model of its DSP (github.com/rommix0/prose2000_reborn) |
| TruVoice | Peter, Sidney, Eager Eddie, Deep Douglas, Biff, Grandpa Amos, Melvin, Alex, Wanda, Julia, Frank, Kit, Harry, Johnny, Rita, Timmy, Wendy | 8000 - 8016 | Centigram's text-to-speech system, the voice of Microsoft Agent and a descendant of the Prose 2000, its 1997 English engine decompiled into C (github.com/RetroBunn/OpenTV); the voices from Frank on are backported from MindMaker's version of the engine, included in TextAssist; not on macOS yet |
| SharpVox | Paul, Beth, Chris, Deborah, Jack, Jess, John, Matt, Pirate, Tommy, Whisper, Dan | 9000 - 9011 | a Klatt formant synthesiser with DECtalk's phonemes (github.com/dectalk/SharpVoxTTS) |
| TGSpeechBox | Adam, Benjamin, Caleb, David, Robert, Beth, Bobby | 10000 - 10006 | Tamas Geczy's formant synthesiser, a fork of NV Access's NV Speech Player, with its US English (github.com/tgeczy/TGSpeechBox); Caleb whispers |
| GM Soundbank | the 128 General MIDI instruments and a drum kit | 100000 - 100127, 100128 | VocalWriter 2.0's own instrument bank and wavetable synthesiser, which played its MIDI tracks |
| SoundFonts | every preset of each SoundFont (.sf2) loaded, up to a thousand | 101000 - 101999 for the first, 102000 - 102999 for the next, and so on | played by TinySoundFont (github.com/schellingb/TinySoundFont) |

Eloquence, BeSTspeech, the Prose 2000, TruVoice, SharpVox, TGSpeechBox and TinySoundFont are compiled in. [Data you supply](#data-you-supply) says what the others need.

### Voice numbers

A voice's number is what a song saves, and it is fixed per engine. A song written with DECtalk Betty still says Betty on a machine without DECtalk, and says why it cannot sing there. The engines that sing have the numbers below 100000, with room for more of them, and the instruments come after, from 100000 on.

Every voice but VocalWriter's own is saved with its name as well, and the name wins if the two ever disagree. TruVoice and SharpVox have traded numbers, so that TruVoice sits beside the Prose 2000 it descends from; a song saved with the old numbers keeps its voices by their names.

VocalWriter's voices are numbered by the program change that picks each, as General MIDI groups them: the singers first, then the breaths and Webster, then the instruments family by family. Six that VocalWriter never finished, Miles, Ellen1, Kae1, Sonny1, Ed1 and Cellos, are in its bank with no program change to pick them. They come last, 81 to 86, and Track settings and Add controller leave them out unless "Show unfinished VocalWriter voices" is turned on, on the Voices tab of Application preferences (Ctrl+Shift+U). A track or controller that sings with one already keeps it, and still shows it.

An older project, or one of VocalWriter Studio's, numbered these voices by their place in the bank. It is renumbered as it opens, and saved as version 3.

### How a song is rendered

Everything renders through one path. A part is cut into phrases at its rests, and the consonants are moved in front of the beat so the vowel lands on it. The part's voice sings each phrase, which goes where the score puts it. Then the parts are panned and mixed, and the ones sharing a reverb setting go through one room.

VocalWriter's voices have [a section of their own](#vocalwriters-own-sequencer). The other engines are all handed the same notes, the same phoneme timings and one shared pitch curve (written note, bend, detune, portamento, vibrato), each in its own terms:

- DECtalk is sung through its phoneme `<duration,pitch>` notation, with a pitch per phoneme in Hz.
- The SSI-263 is driven at register level, its inflection register set every 32 samples.
- Microsoft's vocoder takes twenty pitch knots per acoustic unit.
- MacinTalk is sung through Apple's TUNE notation on Windows. On a Mac its voices are spoken from phonemes and retuned to the score. [MacinTalk](#macintalk), below, has more on both.
- Eloquence's frames are laid out again to the notes and synthesised by its own Klatt synthesiser, with a whole period in every 5 ms frame, then retuned to the curve.
- BeSTspeech's frames are laid out again to the notes one pitch period at a time, and every frame has its period in sixteenths of a sample.
- The Prose 2000's frames are laid out again to the notes and synthesised by its own frame builder and DSP model. It has a whole period in every 10 ms frame and is retuned afterwards, as Eloquence is.
- TruVoice's frames are laid out again to the notes and synthesised by its own synthesiser, with a period in every 10 ms frame. The voices that creak or breathe (Grandpa Amos, Melvin, Alex, Frank, Harry, Wendy) get it exactly, to a 256th of a sample and with the voice's own jitter, so nothing is done to their sound after. The steady ones get it to the whole sample and are retuned. The voices from Frank on are backported from MindMaker's version of the engine, included in TextAssist.
- SharpVox is sung through its singing layer, with a pitch in every 5 ms frame.
- TGSpeechBox's own rules join the sounds, each given the length the studio gives it, and its synthesiser takes the pitch from the curve at every sample.

The voice controls of Song settings are every track's. "Voice controls just for this track" in Track settings gives a track its own, which start as the song's are. One whose field is cleared follows the song's again, and changes with it, while a 0 is the track's own 0.

Track settings greys the voice controls the track's voice does not use. VocalWriter's voices use them all. The others take the vibrato, detune and portamento from the curve, except that DECtalk keeps a vibrato of its own. The SSI-263 takes the colour too, and SharpVox the breath.

A phrase outside the notes an engine sings is moved whole octaves into them:

| engine | notes it sings |
|---|---|
| DECtalk | C1 to G5 (C2 to C5 before it was widened) |
| BeSTspeech | F1 to B5 |
| Eloquence | E1 to D6 |
| Prose 2000 | E1 to F#5 |
| TruVoice | F1 to D6 |
| MacinTalk 3 | G#1 to G5 |
| Apple's other engines | F#1 to D6 |

A new song, and one imported from MIDI, starts with the portamento and reverb VocalWriter's own songs have: a portamento of 40, and reverb room 40 at 24 per cent.

### VocalWriter's own sequencer

VocalWriter's voices get exactly the calls VocalWriter Studio made, so a song sung by them here is the same file, sample for sample, as the one the Python VocalWriter Studio renders. The song settings shape them as they shape the other engines.

"Sing VocalWriter's voices through its own sequencer", on the Voices tab of Settings > Application preferences (Ctrl+Shift+V), is off until it is turned on. It sings them through VocalWriter 2.0's own play path, where its parser places the consonants and its sequencer sings the track. A part exported to WAV is then, sample for sample, what VocalWriter 2.0 sang. A song VocalWriter's voices sing every part of is exported as VocalWriter played it, all the parts at once and through its reverb. In playback each phrase is sung on its own, which comes very near.

A project of VocalWriter Studio's opens here as it was. One saved here numbers VocalWriter's voices by program, which VocalWriter Studio does not.

## Writing a song

### Words and phonemes

Notes are written in VocalWriter's phoneme symbols whichever engine sings them, and each engine translates (the tables are at the top of `src/voices/<engine>.cpp`).

Add word (Ctrl+W) uses VocalWriter's own dictionary, and lays a word over as many notes as are asked for. It divides the word as its hyphens do, "did-n't" on two, or gives a syllable to each note. With more notes than syllables, each syllable is split at its vowel, so "night" on two is n AY, AY t. Notes to use comes into the dialog once the word is looked up, starting on its syllables or the pieces its hyphens make.

Figures are said as words in Add word, in Add text and in a MIDI file's lyrics: 39 and '39 as thirty nine, 1984 as a year, 2nd as second, 60s as sixties, 3.5 as three point five. In Add word and a MIDI file's lyrics, any letter on its own but "a" is its name, so "D J" is d IY, JH EY. In Add text and a MIDI file's lyrics, "the" before a word that starts with a vowel is "thee", DH IY.

Note > Add word to existing note(s) (Ctrl+Shift+W) looks a word up the same way and puts it on the notes already in the track, from the one the cursor is on, passing over rests and controllers. Each note keeps its pitch, length and the rest, so a melody can be given its words without typing a phoneme. The cursor then goes on to the note after, ready for the next word.

Note > Add text (Ctrl+Shift+X) does the same with a whole text at once, its words divided by spaces. The text can be as long as it is, pasted lines and all: Enter looks it up, and Shift+Enter begins a new line. Each word is given its notes one after another, as many as its hyphens or syllables ask, and the list shows the words, each with its phonemes and its notes. Enter on one opens its Phonemes and its Notes to use. Delete takes it out, and the words after it move back onto its notes.

Notes to use above the list is the notes of every word added up, and follows as they change. It starts on what the words come to, but no more than there are from the cursor to the end of the track. Set higher, the first words take a note more each; set lower, the words at the end are left off. Add text never adds notes of its own.

A word not in the dictionary sings AA. A tag in square brackets, [Verse 1] or [Harp], is left out, while words in round ones, a backing part's, are sung.

Preview, after the list, plays the track alone with the text on it, from the word selected on, and is Stop while it plays. If a word is changed or Notes to use is set while it plays, it is heard again at once, as it is now.

### The mod wheel

The mod wheel sits beside pitch bend on every note. It has two fields in the note editor, Mod points for the whole curve and a Mod column in the list, and it is CC 1 when a MIDI file is imported. As General MIDI has it, the wheel is vibrato: at rest the part sings with its own vibrato setting, and turning it up deepens it towards full. VocalWriter's voices get it as their own vibrato-depth control, the others through the shared pitch curve.

### Backing tracks

A backing track is a sound file (WAV, MP3, FLAC or Ogg Vorbis) played under the voices: the band the song is sung over. Track > Add backing track (Ctrl+Shift+B) puts one in the tracks list like any part, with its own volume, pan, mute and solo. Enter on it sets its file and where it starts, in beats from the start of the song, written as a rest's length is: 0 is the start, 1.25 a beat and a quarter in, and below 0 leaves out that much of the file's opening.

Its volume is half to begin with, as a finished recording is far louder than a voice alone. It is mixed in after the reverb, which is the voices' room alone.

A backing track starts on its beat whatever the tempo, but plays at its own speed from there, so changing the tempo moves the voices after that against the recording. An older project, saved with the start in seconds, has it put on the beat the song's tempo gave it. Play from the cursor starts the file at the same moment, and Space on the backing track itself plays from where it starts.

Export audio includes the backing track. Export tracks leaves it out, since it is a file already. The project saves where the file is, and a project sent along with its file in the same folder finds it there. VocalWriter Studio reads such a project too, with the backing track as a part with no notes, though it does not read VocalWriter's voices as numbered here.

A song with no name yet is named after the backing track added to it, as an imported song is after its file. A sound file opened from Explorer or on the command line starts a new song named after it, with the file on a backing track under Voice 1.

A sound file is known by how it begins as well as by its name, so one that is not what its name says, a program renamed to .flac, is refused. Add backing track and the backing track's own window refuse it too. A box says so, as it does for a file of any other kind the program does not open, and for a MIDI file or VocalWriter song that cannot be read.

### Controllers

A controller (Note > Add controller, Ctrl+Shift+C) is a row among the notes that takes no time and is sung by nobody. It changes things from where it stands on:

- A tempo change applies to the entire song, whichever track it is on. Where two tracks change the tempo at one beat, the one higher up wins. Mute and solo leave it in force.
- A time signature change does the same, and a new bar begins where it stands. The Bar column, Go to bar, a rest to the end of the bar, the metronome and Export MIDI count the bars by it from there. Song settings keeps the one the song starts with.
- A pan change moves the track, whatever sings it.
- A voice change has the track sing with another voice, any engine's.
- VocalWriter's controls can be set here too, as a note sets them from a point inside it.

Every engine sings to the tempo, 5 to 500 beats a minute (VocalWriter's went from 10 to 250, in whole beats), and VocalWriter's voices take the changes as their own song's. Song settings has the tempo to two decimal places, as 97.50: type the one you want, or move it a hundredth at a time with Up and Down and a whole beat at a time with Page Up and Page Down.

A track that only ever changes between VocalWriter's voices is sung, with its own sequencer turned on, as VocalWriter sang one, the change being its program change. One that goes from engine to engine is sung phrase by phrase, each phrase cut where the voice changes and sung by the voice in force.

A track holding nothing but tempo and time signature changes sings nothing. The tracks list shows no volume, pan or state for it, Enter on it sets only its name, and mute, solo, volume and pan leave it out. A note added to it makes it a part like any other.

The project keeps a track's controllers beside its notes, so a song without any is the same file as before.

### VocalWriter's controls

VocalWriter's controls are kept on the notes, as its songs keep them (Edit note, VocalWriter controls). A note can have a velocity, and the volume, colour, noise, breath, vibrato, portamento, chorus, detune and bend range from a point in it on, each holding until the next. A rest can have the pitch the next note's first consonants are sung at.

Only VocalWriter's voices sing them, so they are greyed for a note another engine sings. That goes for the velocity too, which to another engine would only be loudness, and a track's volume is that already. The volume is the exception: where another engine sings, the mix follows it.

The bend range and the rest's pitch are the sequencer's. Sung phrase by phrase, a bend is in semitones whatever the range, and the consonants are placed as for every other engine.

A track's velocity, which its notes follow unless they have their own, is 114 to begin with. That is VocalWriter's, whose notes window put a new note in at 90%. Changing it in the track's settings takes the notes' own with it, in proportion: 49 on a track going from 50 to 100 becomes 98, up to 127.

### Numbers outside a field's range

A number outside its field's range is refused in every field, the song settings' and a track's as well as a note's, and in Go to bar. OK says what the field takes, "Consonant length goes from 10 to 100, so 150 is too high.", and gives the field back to be put right. The chorus goes from -100 to 100, the bend range from 0 to 12, and a bend from -24 to 24 semitones.

## Instruments

### The GM Soundbank

This is VocalWriter's General MIDI bank (`GMBank.rsrc`) and the synthesiser it played a song's instrument tracks with, as an engine of its own: a track it plays has an instrument for its voice.

A track it plays can hold chords. A chord is its notes in a row, all but the last at 0 beats, and Edit note, Sounds for, says how long a note sounds when that is not its beats. Several pitches typed into Pitch, as `C4 E4 G4`, make a chord. Ctrl+H plays the note the cursor is on. The list shows "(note)" in place of the phonemes, or on the drum kit the drum.

Each note keeps its velocity, and of VocalWriter's controls an instrument takes the volume, the bend range, the detune and the sustain pedal. Like VocalWriter's voices it plays the whole track, in stereo, and a song exported with both and nothing panned is played as VocalWriter played it.

### Instruments an octave off

A few of the GM Soundbank's instruments sound an octave away from where their notes are. "Compensate for the different octave of certain instruments when using GM Soundbank during playback and export", on the Voices tab of Application preferences (Ctrl+Shift+O), is off until it is turned on. It has the GM Soundbank play programs 29 to 32, 34, 36, 37, 53, 80, 86, 96, 100 and 101 an octave up, and 98 and 102 an octave down, counting from 0, note by note by the instrument each is played with. The drum kit is left as it is.

The notes themselves stay where they are, so a MIDI file exported, or a part put on a SoundFont, has them as written. This is for every track the GM Soundbank plays, a VocalWriter song's as well, which VocalWriter played without it.

### SoundFonts

Settings > Soundbank manager (Ctrl+Shift+K) lists the SoundFonts loaded, each an engine of its own. Load SoundFont adds one (.sf2), and Remove, before it, takes out the one selected in the list. A SoundFont loaded is at the bottom of the Engine box, named after its file without its extension ("SGM-v2.01.sf2" is "SGM-v2.01"). All its own presets are its voices, whatever bank they are in, General MIDI's or not.

Each SoundFont has a thousand voice numbers: the first loaded has 101000 to 101999, the next 102000 to 102999, and so on. One that is removed leaves its numbers to the next one loaded. Presets are numbered in the order of their bank and program, so **only the first 1000 sounds of a SoundFont with more are used**.

A preset in bank 128, a SoundFont's percussion bank, is a drum kit, and so is one in bank 120 or above whose name says it is a kit ("drum", "kit" or "perc"). A SoundFont may have several. A drum kit's notes are shown by the drum, as General MIDI places them, and are left as they are when a track is transposed.

A SoundFont plays as the GM Soundbank does, in stereo, with chords, held notes, velocities, the bend, the detune, the sustain pedal and the volume, and the pan in the mix. It is played as SoundFont players such as VirtualMidiSynth and FluidSynth play it. TinySoundFont alone does not do that, so the program sees to three things itself:

- Each preset's own attenuation is taken at 0.4 of what the SoundFont 2 specification gives, as E-mu's own cards had it.
- Each preset's modulators are followed. With them a SoundFont has the velocity and the key open the filter, shorten the envelopes, tune the note and set its own velocity curve.
- Where a preset sets none of its own, the velocity and the volume are as the specification has them, 40 log10(value / 127) dB, so a note at half the velocity, or under a volume control at half, is 12 dB down.

Of the specification's default modulators, the velocity's on the filter is left out, as VirtualMidiSynth leaves it out. A key struck again before it was let go is let go first, as on a MIDI channel.

The track's volume, which is where a MIDI file's CC 7 by CC 11 comes in, is taken the same way: a track at 50% is 12 dB down, where for the other engines it is 6 dB.

The SoundFonts' paths are kept in the settings file with the other settings, not in the song. A SoundFont's samples are read when one of its voices first plays.

### The default soundbank

The Soundbank manager's last box, Default soundbank, says what plays the parts of a MIDI file that are not sung when it is imported: GM Soundbank (built-in), or one of the SoundFonts. This too is kept in the settings file.

A SoundFont plays each part with its preset in bank 0 of the part's program, failing that the same program in another bank. The drums get its kit at program 0 in bank 128, failing that any kit. A part it has nothing for stays on the GM Soundbank. The [octave a few instruments are off by](#instruments-an-octave-off) is the GM Soundbank's own, and a SoundFont plays the notes as they are.

## Importing

File > Import (Ctrl+I) opens a MIDI file or a VocalWriter song. One named on the command line or opened from the desktop comes in the same way. If it cannot be read, a box of its own says why, to the system's critical stop sound, and is put away with OK.

### VocalWriter songs

Each vocal track of a VocalWriter song (.trk) comes in as a part with everything VocalWriter sang it with: the syllables, phonemes and lyrics, the velocities, VocalWriter's controls, the pitch bends and a voice change wherever the track has one. Each instrument track comes in played by the GM Soundbank, as VocalWriter played it, whatever the default soundbank is, with its notes, velocities, program changes and controls, the drum track on the drum kit.

The song's tempo changes come in on a Tempo track at the top, as a MIDI file's do, with its reverb and its end (File > Song settings, Song end). The karaoke track is left out. VocalWriter's songs turn a track up past 100% now and then, so a track's volume goes to 200%.

With [VocalWriter's own sequencer](#vocalwriters-own-sequencer) turned on, a song opened this way and exported to WAV is, sample for sample, VocalWriter playing it, and so is the project it is saved as.

### MIDI files

Import asks first which parts come in, each ticked or unticked with Space. Every part, ticked to begin with, ticks or unticks all the others, so a few are chosen by unticking it and ticking those.

The parts with words are sung, and the others are played by the default soundbank, as VocalWriter took them in, with the programs the file gives them and channel 10 on the drum kit. When none of the parts chosen has words, Import asks last which are sung, each ticked or unticked with Space and none ticked to begin with. Those come in as parts to sing, their short rests closed and their notes on AA until words are put on them. With none ticked, the default soundbank plays every part.

A part the file leaves unnamed is named after its instrument, as the default soundbank names the instrument it plays the part with: a SoundFont's own name for its preset, its drum kit's for the drums, and "Drums" for the GM Soundbank's drums. So is each part of a track that plays on several channels, a type 0 file's or another's.

Append MIDI (File > Append MIDI, Ctrl+Shift+A) puts the parts of a MIDI file under the song's own tracks, chosen as Import chooses them. Its tempo changes and time signature take the place of the song's.

### Which part sings the lyrics

A type 0 file has every part on one track, and its lyrics are on that track, not on a part. When more than one of the parts chosen could sing them, Import asks which one does, in a box that starts on the first. When only one could, it sings them unasked.

A song may share its lyrics among several parts, a verse each or a line each. When a tenth of the syllables or more, and no fewer than eight, fall outside the notes of the part chosen, Import says how many and asks which part sings the rest. The box has the parts in the same order, without those already singing, each with how many of the syllables left fall on its notes, and starts on the first. Import asks again until little is left over or None is chosen. A word or two sung where the melody rests asks nothing.

A syllable is then sung by every part chosen with a note starting on it, so two parts singing the same words both sing them. Failing that, the first part holding a note through it sings it, and failing that, the part singing the syllables nearest it.

Yamaha's XF files keep their lyrics in a chunk of their own after the track, which is read too, and name the melody's channels. Those of the parts chosen sing the lyrics without the first question, and only what is left outside their notes is asked about.

The command line does the same without asking. It takes the likeliest part, and then another for as long as a part with notes for half of what is left over is there to take it. A file without words is played throughout, and `--sing-all` sings every part.

### What each track keeps

Each track takes its volume from the file at its loudest, CC 7 by CC 11 with both at 127 being 100%, with VocalWriter's volume control against that where it changes. Its pan, CC 10, is the one at its first note, and each change after that is a controller before the note it comes at, sung or played.

Pitch bend is read in semitones from the bend range RPN 0 sets, two until the file first sets it, as a synthesiser takes it. A change of range moves a bend already held, so the GM Soundbank and a SoundFont bend alike.

Velocities come in on every note, sung or played, as VocalWriter took them in. The one most of a track's notes have is the track's, and a note keeps its own where it differs.

A sung part's program changes after its first note are controllers too, changes of voice to the one VocalWriter's own program number picks.

The file's tempo and time signature changes come in on a Tempo track at the top, rests and controllers alone, so each one falls exactly where the file has it. A file with neither has no Tempo track.

### Fitting the lyrics to the notes

A chord in a part that sings is sung on one of its notes, the one with the syllable, or else its top one, from where the chord starts. Notes starting together are a chord. So is a note starting within a 32nd note of one still sounding, as a chord played in by hand is spread, but not a melody sung legato, each note held a little into the next.

A syllable the file gives no note of its own is sung where it falls. One in the middle of a note ("the sea" on one note) divides it there, and one in a rest ("to" before "see") has a note from there to the next, at that note's pitch. Where the note is bent from one pitch to the next as the syllable comes, it is divided where the bend arrives, so the syllable starts on its own pitch.

A syllable coming within a 32nd note of the start of a note that already sings one makes the earlier syllable a pick-up ("og" written on the note of "vir-ker"). It is sung as much before the note, in the rest there, and the note is the later syllable's.

Two kinds of words are not sung: a word in brackets with no note of its own, as a karaoke file names the instrument of an interlude, "(Harp)", and the lyrics without notes before the part's first note, the title and the singer a karaoke file shows first.

A word over several notes that VocalWriter's dictionary does not know is sung as its pieces, if it knows each of them and none is shorter than three letters. "jail-", "birds" is jail and birds, where the letter-to-sound rules would have guessed at jailbirds.

The consonants between two syllables open the second as far as a syllable can begin with them, and the rest close the first: "al-", "right" is AO LX, r AY t, and "coun-", "try" k UX n, t r IY.

### The Importing tab

The Importing tab of Settings > Application preferences (Ctrl+Shift+I) decides how a MIDI file comes in. Everything on it is off until it is turned on, and the last three settings below have keys of their own in the main window.

"Close short rests when importing MIDI" (`--close-rests BEATS` on the command line) takes out a rest between two notes that is no longer than the length set there, a quarter of a beat to begin with. The note before it is held on, its bend and wheel stretched with it, so a line the file has detached is sung legato. "Always close a rest in the middle of a word" takes out a rest between two syllables of one word however long, "al-" held on to "right". A VocalWriter song keeps its rests: it was made for VocalWriter already.

"Sing a vowel held over several notes on its first sound" (Ctrl+Shift+D) is for a word sung on more than one note, as a MIDI file's lyrics leave it, or as Add word lays one over more notes than it has syllables. The vowel stays on its first sound until the last of them, so "day" over three notes is d EH, EH, EY instead of d EY, EY, EY. In the same way AY, AW and AR are held on AA, OY and OR on O, IR on IY, UR on UH and XR on EH. YU goes the other way, its y sung once: "few" over three notes is f YU, UW, UW instead of f YU, YU, YU. Add word follows this setting as well as Import.

"Remove note velocities from sung tracks" (Ctrl+Shift+E, or `--remove-velocities` on the command line) leaves the sung tracks with the track's velocity alone. A VocalWriter song keeps them all.

"Remove volume changes from sung tracks" (Ctrl+Shift+L, or `--remove-volumes` on the command line) leaves the sung tracks the track's volume without the changes on their notes, for a file that swells and fades its melody on every phrase as an instrument would.

### Opening a file while the program is running

A project, MIDI file, VocalWriter song or sound file opened from Explorer or the Finder while the program is running goes to the window already open. With a song open there, it asks whether to discard that song. Yes closes it, the copy kept for recovery with it, and opens the file as it would have opened on its own. No leaves the song as it was and the file unopened. A dialog open in the window is closed first, and the question comes after. Append MIDI and Add backing track are not affected.

## Exporting

### Audio

File > Export audio (Ctrl+Shift+S) writes the whole song to one WAV, FLAC or Ogg Vorbis file, as chosen in the file box or by the name's ending. The kind chosen last is chosen again next time. A FLAC holds exactly the 16-bit samples the WAV would, and Ogg Vorbis is written at quality 6, about 190 kbit/s in stereo. The command line writes whichever the name given to `-o` ends in.

Export tracks (Ctrl+Shift+T) writes each track to a file of its own. It asks for the kind of file first, the same three and the same one to begin with, then for the folder. A window shows how far it has got and can give it up, and it ends with the system's asterisk sound, as Export audio does. On the command line, `--tracks` writes WAVs.

### MIDI

File > Export MIDI (Ctrl+Shift+M) writes the song as a type 1 Standard MIDI File, as VocalWriter's own File > Export did: 240 ticks a beat, the time signature and the tempo, and the changes of each, on a first track, then a track for each part with something to sing or play. It asks first for the MIDI channel of each, as VocalWriter's Set MIDI Channels did, with the drum kit on channel 10 and the others from 1 up to begin with.

A sung note carries its word as a Text event and its phonemes, spelled VocalWriter's way, as a Lyric event, so Import brings it back as it was. A played note is a note. The voice goes out as a program change where one reaches it, the bends with the bend range they need, VocalWriter's volume and sustain pedal as CC 7 and CC 64, the pan as CC 10 and the mod wheel as CC 1. A track's volume scales its velocities, as VocalWriter's track level did.

VocalWriter's export left its other controls out. Here they go on controllers MIDI leaves undefined, which Import reads back: the colour, noise, breath, vibrato depth, vibrato rate, portamento and the rest's pitch on CC 102 to 108, the chorus as 14 bits on CC 20 and 52, and the detune as RPN 1, the fine tuning. A song without them is the file VocalWriter wrote. A backing track is a file already, and is left out.

## Data you supply

Some of the synthesisers' data is compiled in: DECtalk's on Windows, the SSI-263's phoneme ROM, BeSTspeech's tables, Eloquence's language, the Prose 2000's ROM, TruVoice's tables and TGSpeechBox's US English. SharpVox needs no data at all. The rest is not in this program, and is looked for beside the executable, the folder above it, the source tree, and `%SVS_DATA%` (on macOS also the bundle's `Contents/Resources` and the folder the `.app` sits in):

```
assets\                     VocalWriter 2.0's files, laid out as in the
                            VocalWriter repository (VocalWriter.app\...\VocalWriter.rsrc,
                            GMSpeech.rsrc, GMBank.rsrc, EnglishLex)
voices\dectalk\             on macOS, or a build with SVS_DECTALK_STATIC off: DECtalk's
                            library and dtalk_us.dic (scripts\build_dectalk.ps1 makes them)
voices\microsoft\           Sam.spd, Mike.spd, Mary.spd (any of them). Without them, the
                            installed copies are used: Common Files\SpeechEngines\Microsoft\TTS\1033
                            (the SAPI 5 voice package) or Common Files\Microsoft Shared\Speech\1033
                            (Windows XP)
```

On macOS DECtalk is `libtts.dylib`, built here with clang (`scripts/build_dectalk_mac.sh`) and kept in the bundle's `Contents/Frameworks`.

An engine whose data is missing is left out of the Engine boxes, and so is a voice that cannot sing, such as a MacinTalk generation whose files are not there while another's are. Messages says what is missing when the program starts. A track already sung by such a voice keeps it, marked "(not installed)", and says why when it is played.

### MacinTalk

On Windows, MacinTalk is Apple's, run by Panthera. Install Panthera's NVDA add-on (github.com/tgeczy/panthera-speech), which brings its host, `panthera_host.exe`, and extracts the speech files from your own Mac OS X install discs into NVDA's configuration folder. That is where they are looked for, unless "Panthera folder", on the Voices tab of Settings > Application preferences, names somewhere else (NVDA's configuration folder, or a folder holding `panthera_host.exe` and the `tiger`, `leopard`, `snowleopard` and `lion` folders):

```
%APPDATA%\nvda\addons\pantheraspeech\synthDrivers\_panthera\panthera_host.exe
%APPDATA%\nvda\macintalk\tiger\         each with Speech\Voices, Speech\Synthesizers and
%APPDATA%\nvda\macintalk\leopard\       SpeechDictionary.framework; Leopard with libstdc++.6.0.4.dylib,
%APPDATA%\nvda\macintalk\snowleopard\   Snow Leopard with libstdc++.6.0.9.dylib, Lion with
%APPDATA%\nvda\macintalk\lion\          libstdc++.6.0.9.dylib and libc++abi.dylib
```

They are also found as the add-on finds them, by its older folders and pointer files (`leopardspeech-data.txt` and the like, holding a folder's path) and `%TIGER_TREE%`, `%LEOPARD_TREE%`, `%SNOWLEOPARD_TREE%`, `%LION_TREE%`. Besides those, the program looks in a running portable NVDA's `userConfig`, `%NVDA_CONFIG%` for a copy started with `-c`, and `voices\macintalk\` under the data roots (`panthera_host.exe`, the generation folders, or `leopard.txt` and the like naming them). One host is started for each generation the first time it sings, and stays until the program ends.

Fred, Junior, Kathy, Princess, Ralph, Zarvox, Trinoids and Boing (MacinTalk 3), Agnes, Bruce and Victoria (MacinTalk Pro), Vicki, and Alex (Leopard and Snow Leopard) sing on Tiger, Leopard and Snow Leopard. Albert, Bahh, Bubbles, Deranged and Whisper sing in time, on a pitch of their own. Bad News, Bells, Cellos, Good News, Hysterical and Pipe Organ play their own tune whatever they are given, so they cannot sing and are not offered. Tiger from 10.4.5 on (MacinTalk 3.4) cannot run off Apple's hardware.

Lion's voices cannot sing either, and are not offered: through Panthera, 10.7 takes a TUNE and ignores its lengths and pitches. The fault looks to be in Panthera's host. 10.7 moved the reading of TUNE into SpeechDictionary, which hands the notes to MacinTalk as CoreFoundation arrays of dictionaries, and the host's stand-in for CoreFoundation has no `CFArrayCreate`, `CFDictionaryCreate`, `CFArrayGetCount` or `CFArrayGetValueAtIndex`.

The engines are asked for each note without its vibrato, so that a held note is one line of TUNE. A line follows eleven pitch points and no more, and a note cut into several lines is heard starting again at every cut. Each vowel is then measured as sung and moved, a period at a time, onto its exact pitch with the vibrato in. MacinTalk Pro's and Vicki's held vowels, which die away the longer they are held, are kept at the loudness they began at.

On a Mac, MacinTalk needs nothing supplied: the voices are the system's own (System Settings, Accessibility, Spoken Content, System Voice, Manage Voices, under English; macOS now calls Deranged Wobble, Hysterical Jester and Princess Superstar). Apple's engine there no longer takes the TUNE or PHON input, so each syllable is spoken from its phonemes in IPA with a flat baseline near the note. The speech is then retimed and retuned to the score, vibrato, bends and glides included, by pitch-synchronous overlap-add (`src/voices/macintalk_dsp.cpp`).

The list on a Mac shows one set of voices, numbered as Snow Leopard's are on Windows, and a song from Windows sings with the Mac's voice of the same name whichever generation it named. The six voices that play their own tune are not offered there either.

## Updates

The program updates itself the way FastPlay does. When it starts it asks GitHub for the newest release, and if that is newer it offers it, in a window of what is new in it. Update now downloads it, with a progress window, and unpacks it in the temporary folder. Then the program closes (asking first about a song with unsaved changes), a small script puts the new version where the old one was, and the new one opens. On Windows that is the release's zip, copied over the program's folder; on a Mac, the app from the release's disk image, put in place of the one running.

Help > Check for updates asks at any time and says what it found either way. "Check for updates at startup", on the General tab of Settings > Application preferences, turns the check at starting off. Where the program cannot write to its own folder, or on a system with no release, it offers the download or the release's page in the browser instead.

## Build

On Windows the program builds with msys2's mingw64 GCC, CMake and Ninja:

```
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-python git
sh build.sh
```

That gives `build\SingingVoiceStudio.exe`, the editor, and `build\svs.exe`, the same program as a console program. Both are linked statically and need no DLLs of their own.

wxWidgets is fetched from GitHub and built with the program, statically, at a pinned master commit (see CMakeLists.txt), so the first build takes a while longer. So are Xiph's libFLAC, libogg and libvorbis, at pinned releases, for Export audio (cmake/xiph.cmake), and TinySoundFont, at a pinned commit, for the SoundFonts.

Python 3 is for Eloquence, whose build writes its rules and dictionary out of their text with its own tools (cmake/engines/eloquence.cmake). `-DSVS_ENGINES` without `eloquence` builds without it, and without Python.

DECtalk is compiled into both programs (cmake/engines/dectalk.cmake) from the sources, defines and settings of the "Release - ENGLISH_US" build of its DLL. It is compiled with GCC, with its range of notes widened and its scale retuned as the DLL's are, so it sings as the DLL does. Its US English dictionary is compiled in too, and written to the settings folder (`%APPDATA%\Singing Voice Studio`) for DECtalk to open. The dictionary is taken from `voices\dectalk\dtalk_us.dic` if it is there, which Visual Studio builds from DECtalk's word list:

```
powershell -File scripts\build_dectalk.ps1 -DictionaryOnly
```

Otherwise it comes from DECtalk's sources, an earlier build of the same word list. `-DSVS_DECTALK_STATIC=OFF` leaves DECtalk out of the program, to be loaded at run time as `voices\dectalk\DECtalk.dll`, which `scripts\build_dectalk.ps1` without `-DictionaryOnly` builds beside the dictionary.

One script does all of it at once: DECtalk's dictionary, the program, every engine's data gathered beside it, a check that it sings from there, and a zip.

```
powershell -ExecutionPolicy Bypass -File scripts\build_all.ps1          (add -Clean to start afresh)
```

That makes `dist\SingingVoiceStudio\` and `dist\SingingVoiceStudio-<date>.zip`, which runs on any 64-bit Windows with nothing installed. It carries KAE Labs' and Microsoft's data, so it is for your own machines, not for publishing.

`-DSVS_ENGINES="ssi263;microsoft"` (through `SVS_CMAKE_ARGS`) builds without an engine; its voices are not offered, and a song that uses them keeps them.

### macOS

Xcode's command line tools, CMake and Ninja (`brew install cmake ninja`):

```
sh scripts/build_mac.sh
```

That builds wxWidgets statically into `build-deps/wx` the first time, DECtalk with clang, then the program, and gathers every engine's data into `dist/Singing Voice Studio.app` (VocalWriter's files from `assets/` here or a VocalWriter Studio checkout beside this one, Microsoft's from `voices/microsoft`). It checks that each engine sings from inside the bundle, signs it with the Developer ID in the keychain, puts it on `dist/SingingVoiceStudio-<version>-macos-<arch>.dmg`, and has Apple notarize both. `--no-sign` gives a bundle to run here, and `--no-notarize` skips Apple; see the top of the script for the credentials it looks for. `cmake --build build` alone gives `build/SingingVoiceStudio.app` and `build/svs`, which find the data in the source tree.

The program is the same on a Mac, with Cmd where this file says Ctrl and Option where it says Alt, two keys excepted: hearing one note is Option+H, since Cmd+H hides the program, and quitting is Cmd+Q. The lists are native macOS tables there, so VoiceOver reads them, and what a key did is announced through VoiceOver. On the command line the program is `Singing Voice Studio.app/Contents/MacOS/svs`, the same `svs` as on Windows. Settings live in `~/Library/Application Support/Singing Voice Studio`.

### Linux

The build needs wxWidgets 3.2 built on GTK 3, GTK's own headers, CMake and Ninja. On Debian or Ubuntu:

```
sudo apt install g++ git cmake ninja-build pkg-config libwxgtk3.2-dev libgtk-3-dev
cmake -G Ninja -S . -B build
cmake --build build
```

The lists are GTK's own there, every control gives Orca its name and what it wants, and what a key did is announced through Orca. The sounds are the desktop's sound theme, through libcanberra if it is installed. Four keys differ, because Orca keeps Alt+Shift with the arrows for moving about a table: see [The keys](#the-keys).

### Releases

Pushing a tag cuts a release. GitHub Actions (`.github/workflows/release.yml`) builds the Windows zip and the Mac disk image, each with every voice's data in it, checks that each engine sings from it, and puts both on the release for the tag, with the tag's message as its notes.

```
git tag -a v1.4 -m "what is new"
git push origin v1.4
```

The tag must match `SVS_VERSION` in CMakeLists.txt. The voice data is not in the repository: `scripts/voice_data.py` fetches VocalWriter's files from the VocalWriter Studio repository and Microsoft's voices from the newest release that has them, and DECtalk is built from source. The disk image is signed and notarized when the repository has the signing secrets listed at the top of the workflow, and is otherwise signed ad hoc. Run by hand, from the Actions tab, the workflow builds both and keeps them as the run's artifacts without releasing.

The updater (`src/app/update.cpp`) compares `SVS_VERSION` with the newest release's tag and looks among its files for `SingingVoiceStudio-<version>.zip` (one `SingingVoiceStudio` folder inside) and `SingingVoiceStudio-<version>-macos-<arch>.dmg` (with `Singing Voice Studio.app` at its top). Those are the names and layout the workflow gives them, so neither can change without the other. A fork can point it at its own releases with `-DSVS_UPDATE_REPO=owner/repository`.

## The keys

The keys are VocalWriter Studio's, plus a few, and F1 lists them all in a window. On a Mac read Cmd for Ctrl and Option for Alt, and Option+H to hear a note. On Linux an octave is Alt+Page Up and Alt+Page Down, and twice or half as long is Alt+End and Alt+Home. Alt+Shift with the arrows does the same when Orca, which has its own use for those keys, is not running.

| key | what it does |
|---|---|
| F6 | between the tracks list and the notes list |
| Ctrl+T | add a track |
| Ctrl+Shift+B | add a backing track, a sound file played under the voices |
| Enter on a track | its name, voice, volume, pan and voice controls; a backing track's file and where it starts |
| M / S on a track | mute / solo |
| Delete on a track | remove it, or every selected track |
| Ctrl+C / Ctrl+X / Ctrl+V on a track | copy, cut and paste the selected tracks, everything in them |
| Ctrl+A on a track | select every track |
| Alt+Up / Alt+Down on a track | transpose every note of the selected tracks a semitone; with Shift an octave |
| Ctrl+Shift+Up / Ctrl+Shift+Down on a track | the volume of the selected tracks up or down, 1 per cent until another step is set in Application preferences |
| Ctrl+Shift+Right / Ctrl+Shift+Left on a track | the pan of the selected tracks to the right or left, by 1 until another step is set there |
| Ctrl+Up / Ctrl+Down | reorder the parts, or move a note |
| Ctrl+W / Ctrl+N / Ctrl+R | add a word / a note / a rest, after the selected note |
| Ctrl+Shift+W | add a word to the notes already there, from the selected one on |
| Ctrl+Shift+X | add a text to the notes already there, from the selected one on |
| Ctrl+Shift+R | a rest to the end of the bar |
| Ctrl+Shift+C | add a controller: a tempo or time signature change for the entire song |
| Ctrl+E, or Enter on a note | edit it, including its pitch bend |
| Ctrl+L | make the note the cursor is on a rest, as long and at the same pitch, or every selected note when there are several |
| Application key or Shift+F10 | the Track menu on a track, the Note menu on a note, as a context menu |
| Ctrl+D, or Delete | remove it |
| Alt+Up / Alt+Down | transpose a semitone |
| Alt+Right / Alt+Left | a sixteenth note longer or shorter |
| Alt+Shift+Up / Alt+Shift+Down | transpose an octave |
| Alt+Shift+Right / Alt+Shift+Left | twice or half as long |
| Ctrl+Z / Ctrl+Shift+Z | undo / redo |
| Ctrl+C / Ctrl+X / Ctrl+V / Ctrl+A | copy, cut, paste, select all |
| Ctrl+G | go to a bar |
| Ctrl+, | song settings |
| Ctrl+Shift+, | Application preferences |
| Ctrl+Shift+P | hear a note whenever it is nudged |
| Space | play from the cursor, or from where a backing track starts, or stop |
| Ctrl+Shift+F | whether every track's cursor follows the note being sung, and stays where it got to when stopped |
| Ctrl+P / Ctrl+H / Ctrl+M / Ctrl+. | play from the start / hear one note / metronome / stop |
| Ctrl+Shift+N | start an empty song |
| Ctrl+O / Ctrl+S | open and save a project |
| Ctrl+I | import a MIDI file or a VocalWriter song |
| Ctrl+Shift+A | append a MIDI file under the song's tracks |
| Ctrl+Shift+I | the Importing tab of Application preferences: the rests closed, and what the sung tracks keep of their velocities, volume changes and held vowels |
| Ctrl+Shift+E | whether importing MIDI removes the note velocities from the sung tracks |
| Ctrl+Shift+L | whether importing MIDI removes the volume changes from the sung tracks |
| Ctrl+Shift+D | whether importing MIDI and adding a word sing a vowel held over several notes on its first sound |
| Ctrl+Shift+O | whether the GM Soundbank makes good the octave a few of its instruments are off by |
| Ctrl+Shift+V | whether VocalWriter's voices are sung through its own sequencer |
| Ctrl+Shift+U | whether VocalWriter's unfinished voices are offered with the others |
| Ctrl+Shift+K | the Soundbank manager: SoundFonts and the default soundbank |
| Ctrl+Shift+S / Ctrl+Shift+T | export one WAV, FLAC or Ogg Vorbis file / one per track |
| Ctrl+Shift+M | export a MIDI file |

## From the command line

```
svs song.vws -o song.wav
svs song.vws -o song.flac
svs tune.mid -o tune.wav --voice "DECtalk Betty" --tempo 96
svs band.mid -o band.wav --sing-all
svs song.vws --tracks stems
svs --list-voices
svs --pronounce daisy bicycle
```

Some settings have no option here and are taken as the window was last left: whether VocalWriter's voices go through its own sequencer, the octave compensation, the SoundFonts loaded and the default soundbank, rests closed in the middle of a word, and held vowels.

## Layout

```
src/app/       the window, the dialogs, the command line (studio.cpp is VocalWriter
               Studio's app/studio.py, method for method; widgets.h is the list
               that is wxListCtrl on Windows and a native table on macOS and Linux;
               announce.cpp, announce_mac.mm and announce_gtk.cpp speak to the
               screen reader; sounds.cpp has the system's sounds;
               update.cpp finds, downloads and installs a newer release)
src/core/      the song, projects, MIDI import, phonology, settings and recovery
src/audio/     the mixer (VocalWriter Studio's ppc/engine.py), WAV, FLAC and Ogg Vorbis
               files (encode.cpp), the player
               (player.cpp on Windows, player_mac.mm on macOS)
src/voices/    singer.h (what an engine is asked to do), the engines, the shared
               pitch curve; soundfont.cpp plays SoundFonts through TinySoundFont
engine/        VocalWriter's synthesiser in C (VocalWriterC)
third_party/   DECtalk, the SSI-263, Microsoft Sam's reconstruction, SharpVox,
               TGSpeechBox, BeSTspeech, Eloquence, the Prose 2000, TruVoice (OpenTV),
               nlohmann/json
scripts/       the Windows build (build_all.ps1, build_dectalk.ps1) and the macOS
               build (build_mac.sh, build_dectalk_mac.sh)
tests/engines/ a standalone sing test for each engine
```

## Licences

The code here is MIT, as VocalWriter Studio's is. VocalWriter 2.0 and its data are KAE Labs'. DECtalk, the SSI-263 emulation, the Sam reconstruction, SharpVox, TGSpeechBox, openbst and OpenEVV carry their own licences in `third_party/`.

BeSTspeech's tables, compiled in from openbst, are Berkeley Speech Technologies' and later HumanWare's (see its LICENSE), and Eloquence's US English, compiled in from OpenEVV, is IBM's (see its NOTICE). Prose 2000 Reborn states no licence of its own and is used with its author's permission, and the Prose 2000's firmware and ROM data it is decompiled from are Speech Plus's and Telesensory Systems'. OpenTV, which TruVoice is compiled from, is MIT, but the 1997 English engine's tables it is compiled in with are Centigram's (see its NOTICE). Microsoft's voice files are Microsoft's and are not included.
