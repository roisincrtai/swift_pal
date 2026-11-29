#include "game.hpp"

#include "engine.hpp"

#include "libnxscale/nxscale.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace swiftpal::engine {

namespace {

void placeFrame(const nx::Frame &frame, std::vector<std::uint32_t> &image) {
    constexpr int kWidth = renderer::Surface::kWidth;
    constexpr int kHeight = renderer::Surface::kHeight;
    std::fill(image.begin(), image.end(), 0xff000000u);
    const int x0 = std::max(0, (kWidth - frame.width) / 2);
    const int y0 = std::max(0, (kHeight - frame.height) / 2);
    const int columns = std::min(frame.width, kWidth - x0);
    const int rows = std::min(frame.height, kHeight - y0);
    if (columns <= 0) {
        return;
    }
    for (int y = 0; y < rows; ++y) {
        const std::uint8_t *source =
            frame.data[0].data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(frame.linesize[0]);
        std::memcpy(image.data() + static_cast<std::size_t>((y0 + y) * kWidth + x0), source,
                    static_cast<std::size_t>(columns) * sizeof(std::uint32_t));
    }
}

}

bool Game::playVideo(const std::string &name) {
    const auto path = data_.file(name);
    if (!path) {
        return false;
    }
    std::unique_ptr<nx::FormatContext> format;
    if (nx::FormatContext::open_input(format, path->string()) < 0) {
        return false;
    }
    const int videoIndex = format->find_best_stream(nx::MediaType::VIDEO);
    if (videoIndex < 0) {
        return false;
    }
    const nx::Stream &videoStream = *format->streams[static_cast<std::size_t>(videoIndex)];
    auto video = openDecoder(videoStream);
    if (!video) {
        return false;
    }
    const int audioIndex = format->find_best_stream(nx::MediaType::AUDIO);
    std::unique_ptr<nx::CodecContext> audio;
    if (audioIndex >= 0) {
        audio = openDecoder(*format->streams[static_cast<std::size_t>(audioIndex)]);
    }
    const double timeBase = nx::q2d(videoStream.time_base);

    requestMusic(0, false);
    mixer_.clearQueue();
    clearPresses();
    const Nanos start = now();

    std::unique_ptr<nx::ResampleContext> resampler;
    std::unique_ptr<nx::ScaleContext> scaler;
    std::vector<std::uint32_t> image(static_cast<std::size_t>(renderer::Surface::kPixels));
    SampleBuffer samples;
    bool skipped = false;
    nx::Packet packet;
    while (!skipped && format->read_frame(packet) >= 0) {
        checkStop();
        if (audio && packet.stream_index == audioIndex) {
            audio->send_packet(&packet);
            nx::Frame frame;
            while (audio->receive_frame(frame) >= 0) {
                if (!resampler) {
                    resampler = makeResampler(frame);
                    if (!resampler) {
                        break;
                    }
                }
                samples.clear();
                if (appendConverted(*resampler, &frame, samples) > 0) {
                    mixer_.pushQueue(samples.data(), samples.size());
                }
            }
        } else if (packet.stream_index == videoIndex) {
            video->send_packet(&packet);
            nx::Frame frame;
            while (!skipped && video->receive_frame(frame) >= 0) {
                if (!scaler) {
                    scaler = nx::ScaleContext::get_context(frame.width, frame.height,
                                                           static_cast<nx::PixelFormat>(frame.format), frame.width,
                                                           frame.height, nx::PixelFormat::BGRA, nx::SCALE_POINT);
                    if (!scaler) {
                        return false;
                    }
                }
                nx::Frame converted;
                if (scaler->scale_frame(converted, frame) < 0) {
                    continue;
                }
                const auto offset = static_cast<Nanos>(
                    std::trunc(static_cast<double>(frame.pts) * timeBase * 1'000'000.0));
                const Nanos due = start + offset * 1000;
                while (now() < due) {
                    if (peekPresses() & (KeySearch | KeyMenu)) {
                        skipped = true;
                        break;
                    }
                    sleepMs(2);
                }
                if (skipped) {
                    break;
                }
                placeFrame(converted, image);
                publishVideoFrame(image.data());
            }
        }
    }
    if (skipped) {
        mixer_.clearQueue();
    } else {
        while (mixer_.queueFrames() > 0 && (peekPresses() & (KeySearch | KeyMenu)) == 0) {
            sleepMs(20);
        }
        mixer_.clearQueue();
    }
    clearPresses();
    output_.blackout();
    canvas_.fill(0);
    return true;
}

}
