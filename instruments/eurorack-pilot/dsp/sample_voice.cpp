#include "modules.h"
#include "sample_profile.h"

#include <windows.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

// The WAV is a resource of whichever module links this implementation.
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace eurorack_pilot {
namespace {

using Bytes = std::span<const std::uint8_t>;

std::uint16_t U16(const std::uint8_t* src) {
    return static_cast<std::uint16_t>(src[0] | (src[1] << 8));
}

std::uint32_t U32(const std::uint8_t* src) {
    return U16(src) | (static_cast<std::uint32_t>(U16(src + 2)) << 16);
}

struct Wav {
    Bytes pcm;
    std::uint32_t rate = 0;
    std::uint16_t channels = 0;

    bool Read(Bytes bytes) {
        if(bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4)
           || std::memcmp(bytes.data() + 8, "WAVE", 4))
            return false;
        const auto riff_size = static_cast<std::size_t>(U32(bytes.data() + 4));
        if(riff_size < 4 || riff_size > bytes.size() - 8)
            return false;
        bytes = bytes.subspan(12, riff_size - 4);
        while(bytes.size() >= 8) {
            const auto payload = static_cast<std::size_t>(U32(bytes.data() + 4));
            const auto padded = payload + (payload % 2);
            if(padded > bytes.size() - 8)
                return false;
            const auto chunk = bytes.subspan(8, payload);
            if(std::memcmp(bytes.data(), "fmt ", 4) == 0) {
                if(chunk.size() < 16 || U16(chunk.data()) != 1 || U16(chunk.data() + 14) != 16)
                    return false;
                channels = U16(chunk.data() + 2);
                rate = U32(chunk.data() + 4);
                if((channels != 1 && channels != 2) || rate == 0
                   || U16(chunk.data() + 12) != 2 * channels)
                    return false;
            } else if(std::memcmp(bytes.data(), "data", 4) == 0) {
                pcm = chunk;
            }
            bytes = bytes.subspan(8 + padded);
        }
        return bytes.empty() && channels > 0 && Frames() >= 2 && pcm.size() % (2 * channels) == 0;
    }

    std::size_t Frames() const { return pcm.size() / (2 * channels); }
    float At(std::size_t frame, int channel) const {
        const auto index = frame * channels + (channels == 1 ? 0 : channel);
        return static_cast<float>(std::bit_cast<std::int16_t>(U16(pcm.data() + 2 * index))) / 32768.0f;
    }
};

class SampleVoice final : public Voice {
public:
    bool Prepare() override {
        const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
        const auto resource = FindResourceW(module, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10));
        if(!resource)
            return false;
        const auto handle = LoadResource(module, resource);
        if(!handle)
            return false;
        const auto* data = static_cast<const std::uint8_t*>(LockResource(handle));
        return data && sample_.Read({data, SizeofResource(module, resource)});
    }

    void Reset() override {
        position_ = gain_ = 0;
        left_ = right_ = 0;
        start_ = released_ = false;
    }
    void Strike(int pitch, int velocity) override {
        pitch_ = pitch;
        gain_ = static_cast<float>(velocity) / 127.0f;
        start_ = true;
        released_ = false;
    }
    void Release() override { released_ = true; }

    void Render(const Tone& tone, AudioBlock left, AudioBlock right) override {
        const auto last = static_cast<double>(sample_.Frames() - 1);
        if(start_) {
            position_ = last * std::min(0.99f, tone.parameters[0]);
            left_ = right_ = 0;
            start_ = false;
        }
        const double pitch = pitch_ - kSampleRoot + static_cast<double>(tone.semitones);
        const double stride = sample_.rate * std::exp2(pitch / 12.0) / kRate;
        const float brightness = 0.025f + 0.975f * tone.timbre * tone.timbre;
        const float fade = std::exp(-1.0f / (static_cast<float>(kRate) * (0.02f + 1.5f * tone.decay)));
        for(int i = 0; i < kQuantum; ++i) {
            if(gain_ < 1e-6f || position_ >= last) {
                left[i] = right[i] = 0;
                continue;
            }
            const auto frame = static_cast<std::size_t>(position_);
            const auto fraction = static_cast<float>(position_ - static_cast<double>(frame));
            const float a = std::lerp(sample_.At(frame, 0), sample_.At(frame + 1, 0), fraction);
            const float b = std::lerp(sample_.At(frame, 1), sample_.At(frame + 1, 1), fraction);
            left_ += brightness * (a - left_);
            right_ += brightness * (b - right_);
            left[i] = gain_ * left_;
            right[i] = gain_ * right_;
            position_ += stride;
            if(released_)
                gain_ *= fade;
        }
    }
private:
    Wav sample_;
    int pitch_ = kSampleRoot;
    double position_ = 0;
    float gain_ = 0;
    float left_ = 0, right_ = 0;
    bool start_ = false;
    bool released_ = false;
};

} // namespace

std::unique_ptr<Voice> MakeVoice() { return std::make_unique<SampleVoice>(); }

const std::array<Parameter, kEngineSlots>& EngineParameters() {
    static constexpr std::array<Parameter, kEngineSlots> controls{{{"Sample Start", 0}}};
    return controls;
}

} // namespace eurorack_pilot
