#include "audio/player.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>

#include "miniaudio.h"
#include "voices/singer.h"

namespace svs {

// One output device, opened the first time something is played and kept;
// started for each sound and stopped when it ends or is stopped. The audio
// thread reads the samples it is given and nothing else: the buffer is
// swapped under a lock held for that alone, so it hardly ever waits on the
// window. A song is megabytes, so none is let go of until after it.
struct Player::Impl {
    using Samples = std::shared_ptr<const std::vector<float>>;
    //: how long one sound takes to go over into the one swapped for it, in
    //: frames: 10 ms
    static constexpr size_t kOver = kSampleRate / 100;

    ma_device device;
    bool opened = false;
    //: the device asked for by name, empty for the system's own, and whether
    //: it was not there; one by name is opened in a context of its own, which
    //: the names are listed from
    std::string wanted;
    bool absent = false;
    ma_context context;
    bool listing = false;
    std::mutex mu;
    Samples samples;
    int channels = 1;
    //: the sound swapped out, and the frames of it still to be heard
    Samples was;
    int was_channels = 1;
    size_t over = 0;
    std::atomic<size_t> frame{0};
    std::atomic<bool> done{true};

    static void callback(ma_device *d, void *out, const void *, ma_uint32 count) {
        Impl *self = static_cast<Impl *>(d->pUserData);
        float *o = static_cast<float *>(out);
        std::memset(o, 0, sizeof(float) * count * 2);
        std::lock_guard<std::mutex> lock(self->mu);
        if (!self->samples || self->done) return;
        const std::vector<float> &y = *self->samples;
        size_t ch = size_t(self->channels);
        size_t frames = y.size() / ch;
        size_t at = self->frame;
        size_t n = 0;
        for (; n < count && at + n < frames; ++n) {
            float l = y[(at + n) * ch];
            float r = ch == 2 ? y[(at + n) * ch + 1] : l;
            if (self->over > 0) {
                const std::vector<float> &w = *self->was;
                size_t wch = size_t(self->was_channels), i = (at + n) * wch;
                float part = float(self->over--) / float(kOver + 1);
                l += ((i < w.size() ? w[i] : 0.0f) - l) * part;
                r += ((i < w.size() ? w[i + wch - 1] : 0.0f) - r) * part;
            }
            o[n * 2] = l;
            o[n * 2 + 1] = r;
        }
        self->frame = at + n;
        if (at + n >= frames) self->done = true;
    }

    bool open() {
        if (opened) return true;
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_f32;
        c.playback.channels = 2;
        c.sampleRate = kSampleRate;
        c.dataCallback = callback;
        c.pUserData = this;
        absent = false;
        if (!wanted.empty()) {
            if (!listing) listing = ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS;
            ma_device_id id;
            if (listing && find(&context, wanted, &id)) {
                c.playback.pDeviceID = &id;
                opened = ma_device_init(&context, &c, &device) == MA_SUCCESS;
                c.playback.pDeviceID = nullptr;
            }
            absent = !opened;
        }
        if (!opened) opened = ma_device_init(nullptr, &c, &device) == MA_SUCCESS;
        return opened;
    }

    void close() {
        if (opened) ma_device_uninit(&device);
        opened = false;
    }

    //: what each playback device is, told to `each` until it says to stop
    template <class Each>
    static void list(ma_context *ctx, Each each) {
        ma_device_info *info = nullptr;
        ma_uint32 count = 0;
        // miniaudio's stand-in for a machine with no sound is not a choice
        if (ctx->backend == ma_backend_null) return;
        if (ma_context_get_devices(ctx, &info, &count, nullptr, nullptr) != MA_SUCCESS) return;
        for (ma_uint32 i = 0; i < count; ++i)
            if (!each(info[i])) return;
    }

    static bool find(ma_context *ctx, const std::string &name, ma_device_id *id) {
        bool found = false;
        list(ctx, [&](const ma_device_info &d) {
            found = name == d.name;
            if (found) *id = d.id;
            return !found;
        });
        return found;
    }
};

Player::Player() : impl_(new Impl) {}

Player::~Player() {
    impl_->close();
    if (impl_->listing) ma_context_uninit(&impl_->context);
}

std::vector<std::string> Player::devices() {
    std::vector<std::string> out;
    ma_context context;
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) return out;
    Impl::list(&context, [&out](const ma_device_info &d) {
        // two of one name are one choice: the first is what it finds
        if (*d.name && std::find(out.begin(), out.end(), d.name) == out.end()) out.push_back(d.name);
        return true;
    });
    ma_context_uninit(&context);
    return out;
}

void Player::use(const std::string &device) {
    if (device == impl_->wanted) return;
    stop();
    impl_->close();
    impl_->wanted = device;
    impl_->absent = false;
}

bool Player::missing() const { return impl_->absent; }

bool Player::play(std::shared_ptr<const std::vector<float>> samples, int channels) {
    if (!samples || samples->empty()) return false;
    // one that was not there may have been plugged in since
    if (impl_->opened && impl_->absent && !ma_device_is_started(&impl_->device)) impl_->close();
    if (!impl_->open()) return false;
    Impl::Samples was;
    {
        std::lock_guard<std::mutex> lock(impl_->mu);
        impl_->samples.swap(samples);
        impl_->was.swap(was);
        impl_->over = 0;
        impl_->channels = channels == 2 ? 2 : 1;
        impl_->frame = 0;
        impl_->done = false;
    }
    if (ma_device_is_started(&impl_->device)) return true;
    if (ma_device_start(&impl_->device) == MA_SUCCESS) return true;
    if (impl_->wanted.empty()) return false;
    // the one chosen has been unplugged since it was opened
    impl_->close();
    return impl_->open() && ma_device_start(&impl_->device) == MA_SUCCESS;
}

bool Player::swap(std::shared_ptr<const std::vector<float>> samples, int channels) {
    if (!samples || samples->empty()) return false;
    std::lock_guard<std::mutex> lock(impl_->mu);
    if (impl_->done || !impl_->samples) return false;
    // what `samples` is left with, the sound before last, goes after the lock
    impl_->samples.swap(samples);
    impl_->was.swap(samples);
    impl_->was_channels = impl_->channels;
    impl_->over = Impl::kOver;
    impl_->channels = channels == 2 ? 2 : 1;
    return true;
}

void Player::stop() {
    Impl::Samples samples, was;
    {
        std::lock_guard<std::mutex> lock(impl_->mu);
        impl_->done = true;
        impl_->samples.swap(samples);
        impl_->was.swap(was);
        impl_->over = 0;
    }
    if (impl_->opened && ma_device_is_started(&impl_->device)) ma_device_stop(&impl_->device);
}

double Player::seconds() const { return double(impl_->frame) / kSampleRate; }

bool Player::playing() {
    if (!impl_->done) return true;
    // finished by itself: let the device go quiet rather than run on silence
    if (impl_->opened && ma_device_is_started(&impl_->device)) ma_device_stop(&impl_->device);
    return false;
}

}  // namespace svs
