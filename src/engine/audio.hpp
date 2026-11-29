#pragma once

#include "bitmap.hpp"

#include "libnxcodec/nxcodec.hpp"
#include "libnxformat/nxformat.hpp"
#include "libnxresample/nxresample.hpp"

#include <cstddef>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

namespace swiftpal::engine {

using SampleBuffer = std::vector<float>;

std::unique_ptr<nx::CodecContext> openDecoder(const nx::Stream &stream);
std::unique_ptr<nx::ResampleContext> makeResampler(const nx::Frame &frame);
int appendConverted(nx::ResampleContext &resampler, const nx::Frame *frame, SampleBuffer &out);

class MusicStream {
public:
    static std::unique_ptr<MusicStream> open(const std::filesystem::path &path, bool loop);

    int fill(float *out, int frames);

private:
    MusicStream() = default;

    bool decodeMore();

    std::unique_ptr<nx::FormatContext> format_;
    std::unique_ptr<nx::CodecContext> decoder_;
    std::unique_ptr<nx::ResampleContext> resampler_;
    std::vector<std::uint8_t> packet_;
    SampleBuffer pending_;
    std::size_t served_ = 0;
    bool loop_ = false;
    bool ended_ = false;
};

SampleBuffer decodeSound(resource::ByteView chunk);

class Mixer {
public:
    static constexpr int kRate = 44100;
    static constexpr int kChannels = 2;
    static constexpr std::size_t kMaxVoices = 16;

    Mixer();
    ~Mixer();

    void render(float *out, int frames);
    void setMusic(std::unique_ptr<MusicStream> music);
    void startVoice(std::shared_ptr<const SampleBuffer> buffer);
    void pushQueue(const float *samples, std::size_t count);
    void clearQueue();
    std::size_t queueFrames();

private:
    struct Voice {
        std::shared_ptr<const SampleBuffer> buffer;
        std::size_t position = 0;
    };

    std::mutex mutex_;
    std::unique_ptr<MusicStream> music_;
    std::vector<Voice> voices_;
    std::deque<float> queue_;
    std::vector<float> scratch_;
};

}
