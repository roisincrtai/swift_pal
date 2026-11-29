#include "audio.hpp"

#include "libnxutil/error.hpp"

#include <algorithm>

namespace swiftpal::engine {

std::unique_ptr<nx::CodecContext> openDecoder(const nx::Stream &stream) {
    const nx::Codec *codec = nx::find_decoder(stream.codecpar.codec_id);
    if (codec == nullptr) {
        return nullptr;
    }
    auto context = nx::CodecContext::alloc_context3(codec);
    if (!context || nx::parameters_to_context(*context, stream.codecpar) < 0) {
        return nullptr;
    }
    context->pkt_timebase = stream.time_base;
    if (context->open2() < 0) {
        return nullptr;
    }
    return context;
}

std::unique_ptr<nx::ResampleContext> makeResampler(const nx::Frame &frame) {
    auto resampler = nx::ResampleContext::alloc_set_opts2(nx::channel_layout_default(Mixer::kChannels),
                                                          nx::SampleFormat::FLT, Mixer::kRate, frame.ch_layout,
                                                          static_cast<nx::SampleFormat>(frame.format),
                                                          frame.sample_rate);
    if (!resampler || resampler->init() < 0) {
        return nullptr;
    }
    return resampler;
}

int appendConverted(nx::ResampleContext &resampler, const nx::Frame *frame, SampleBuffer &out) {
    nx::Frame converted;
    const int count = resampler.convert_frame(converted, frame);
    if (count > 0) {
        const auto *samples = reinterpret_cast<const float *>(converted.data[0].data());
        out.insert(out.end(), samples, samples + static_cast<std::size_t>(count) * Mixer::kChannels);
    }
    return count;
}

std::unique_ptr<MusicStream> MusicStream::open(const std::filesystem::path &path, bool loop) {
    std::unique_ptr<MusicStream> stream(new MusicStream);
    if (nx::FormatContext::open_input(stream->format_, path.string()) < 0) {
        return nullptr;
    }
    const int index = stream->format_->find_best_stream(nx::MediaType::AUDIO);
    if (index < 0) {
        return nullptr;
    }
    stream->decoder_ = openDecoder(*stream->format_->streams[static_cast<std::size_t>(index)]);
    if (!stream->decoder_) {
        return nullptr;
    }
    nx::Packet packet;
    if (stream->format_->read_frame(packet) < 0) {
        return nullptr;
    }
    stream->packet_ = packet.data;
    stream->decoder_->send_packet(&packet);
    stream->decoder_->send_packet(nullptr);
    stream->loop_ = loop;
    return stream;
}

bool MusicStream::decodeMore() {
    int emptyRestarts = 0;
    for (;;) {
        nx::Frame frame;
        const int result = decoder_->receive_frame(frame);
        if (result >= 0) {
            if (!resampler_) {
                resampler_ = makeResampler(frame);
                if (!resampler_) {
                    ended_ = true;
                    return false;
                }
            }
            if (appendConverted(*resampler_, &frame, pending_) > 0) {
                return true;
            }
            continue;
        }
        if (result == nx::ERROR_EOF && loop_ && emptyRestarts < 2) {
            ++emptyRestarts;
            decoder_->flush_buffers();
            nx::Packet packet;
            packet.data = packet_;
            packet.pts = 0;
            packet.dts = 0;
            decoder_->send_packet(&packet);
            decoder_->send_packet(nullptr);
            continue;
        }
        ended_ = true;
        return false;
    }
}

int MusicStream::fill(float *out, int frames) {
    const std::size_t wanted = static_cast<std::size_t>(frames) * Mixer::kChannels;
    std::size_t filled = 0;
    while (filled < wanted) {
        if (served_ < pending_.size()) {
            const std::size_t count = std::min(wanted - filled, pending_.size() - served_);
            std::copy_n(pending_.begin() + static_cast<std::ptrdiff_t>(served_), count, out + filled);
            served_ += count;
            filled += count;
            continue;
        }
        pending_.clear();
        served_ = 0;
        if (ended_ || !decodeMore()) {
            break;
        }
    }
    return static_cast<int>(filled / Mixer::kChannels);
}

SampleBuffer decodeSound(resource::ByteView chunk) {
    SampleBuffer out;
    std::unique_ptr<nx::FormatContext> format;
    auto io = nx::IOContext::from_memory(std::vector<std::uint8_t>(chunk.begin(), chunk.end()), "sound.wav");
    if (!io || nx::FormatContext::open_input(format, std::move(io)) < 0) {
        return out;
    }
    const int index = format->find_best_stream(nx::MediaType::AUDIO);
    if (index < 0) {
        return out;
    }
    auto decoder = openDecoder(*format->streams[static_cast<std::size_t>(index)]);
    if (!decoder) {
        return out;
    }
    std::unique_ptr<nx::ResampleContext> resampler;
    auto drain = [&] {
        nx::Frame frame;
        while (decoder->receive_frame(frame) >= 0) {
            if (!resampler) {
                resampler = makeResampler(frame);
                if (!resampler) {
                    return;
                }
            }
            appendConverted(*resampler, &frame, out);
        }
    };
    nx::Packet packet;
    while (format->read_frame(packet) >= 0) {
        if (packet.stream_index == index) {
            decoder->send_packet(&packet);
            drain();
        }
    }
    decoder->send_packet(nullptr);
    drain();
    if (resampler) {
        appendConverted(*resampler, nullptr, out);
    }
    return out;
}

Mixer::Mixer() = default;

Mixer::~Mixer() = default;

void Mixer::render(float *out, int frames) {
    const std::size_t count = static_cast<std::size_t>(frames) * kChannels;
    std::lock_guard lock(mutex_);
    std::fill(out, out + count, 0.0f);
    if (music_) {
        scratch_.assign(count, 0.0f);
        music_->fill(scratch_.data(), frames);
        for (std::size_t i = 0; i < count; ++i) {
            out[i] = out[i] + scratch_[i] * 0.8f;
        }
    }
    for (Voice &voice : voices_) {
        const std::size_t take = std::min(count, voice.buffer->size() - voice.position);
        const float *source = voice.buffer->data() + voice.position;
        for (std::size_t i = 0; i < take; ++i) {
            out[i] += source[i];
        }
        voice.position += take;
    }
    std::erase_if(voices_, [](const Voice &voice) { return voice.position >= voice.buffer->size(); });
    const std::size_t take = std::min(count, queue_.size());
    for (std::size_t i = 0; i < take; ++i) {
        out[i] += queue_[i];
    }
    queue_.erase(queue_.begin(), queue_.begin() + static_cast<std::ptrdiff_t>(take));
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = std::clamp(out[i], -1.0f, 1.0f);
    }
}

void Mixer::setMusic(std::unique_ptr<MusicStream> music) {
    std::unique_lock lock(mutex_);
    std::swap(music_, music);
    lock.unlock();
}

void Mixer::startVoice(std::shared_ptr<const SampleBuffer> buffer) {
    if (!buffer || buffer->empty()) {
        return;
    }
    std::lock_guard lock(mutex_);
    if (voices_.size() >= kMaxVoices) {
        voices_.erase(voices_.begin());
    }
    voices_.push_back({std::move(buffer), 0});
}

void Mixer::pushQueue(const float *samples, std::size_t count) {
    std::lock_guard lock(mutex_);
    queue_.insert(queue_.end(), samples, samples + count);
}

void Mixer::clearQueue() {
    std::lock_guard lock(mutex_);
    queue_.clear();
}

std::size_t Mixer::queueFrames() {
    std::lock_guard lock(mutex_);
    return queue_.size() / kChannels;
}

}
