// player.h -- playing audio straight from memory, and knowing whether it is
// still playing.
//
// That second part is why this exists: without it one key cannot both start
// the song and stop it. It used to play WAV files -- Windows' media control
// interface on Windows, an AVAudioPlayer on the Mac -- which meant every Play
// wrote the whole song to disk and read it back before a sound came out. Now
// the samples go from the mixer to the sound card through miniaudio, the same
// on every system, and nothing touches the disk.
#pragma once

#include <memory>
#include <string>
#include <vector>

namespace svs {

class Player {
public:
    Player();
    ~Player();
    //: The sound devices there are to play through, by name.
    static std::vector<std::string> devices();
    //: Play through the device of this name from the next sound on, or the
    //: system's own if it is empty. What is playing stops.
    void use(const std::string &device);
    //: Whether the device named was not there when the last sound was played,
    //: which the system's own played instead. It is looked for again each time.
    bool missing() const;
    //: Start these samples from the beginning: interleaved when `channels`
    //: is 2, 44.1 kHz. True if they are playing. The samples are shared, not
    //: copied, so starting a long song is instant.
    bool play(std::shared_ptr<const std::vector<float>> samples, int channels);
    //: Go on with these samples from where the sound has got to, as when the
    //: metronome is turned on while playing. False if nothing is playing.
    bool swap(std::shared_ptr<const std::vector<float>> samples, int channels);
    void stop();
    //: Whether a sound is still playing.
    bool playing();
    //: How far into the sound the device has been given, in seconds.
    double seconds() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace svs
