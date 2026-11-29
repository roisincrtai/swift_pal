#include "engine.hpp"

#include "libnxutil/plugin.hpp"

#include <CoreFoundation/CoreFoundation.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using swiftpal::engine::Engine;
using namespace std::chrono_literals;

struct InputEvent {
    std::int64_t ms = 0;
    bool down = true;
    std::uint32_t key = 0;
};

std::uint64_t fnv(const void *bytes, std::size_t size, std::uint64_t hash = 1469598103934665603ull) {
    const auto *p = static_cast<const unsigned char *>(bytes);
    for (std::size_t i = 0; i < size; ++i) {
        hash = (hash ^ p[i]) * 1099511628211ull;
    }
    return hash;
}

std::string hex(std::uint64_t value) {
    char text[17];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(value));
    return text;
}

std::uint32_t keyNamed(const std::string &name) {
    using namespace swiftpal::engine;
    if (name == "Up") return KeyUp;
    if (name == "Down") return KeyDown;
    if (name == "Left") return KeyLeft;
    if (name == "Right") return KeyRight;
    if (name == "Search") return KeySearch;
    if (name == "Menu") return KeyMenu;
    return 0;
}

bool readInput(const std::string &path, std::vector<InputEvent> &events, std::string &error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot read " + path;
        return false;
    }
    std::string line;
    int number = 0;
    while (std::getline(in, line)) {
        ++number;
        if (auto hash = line.find('#'); hash != std::string::npos) {
            line.erase(hash);
        }
        std::istringstream fields(line);
        std::int64_t ms = 0;
        std::string action;
        std::string key;
        if (!(fields >> ms)) {
            continue;
        }
        fields >> action >> key;
        const std::uint32_t code = keyNamed(key);
        if (code == 0 || (action != "down" && action != "up" && action != "tap")) {
            error = path + ":" + std::to_string(number) + ": expected '<ms> down|up|tap <key>'";
            return false;
        }
        if (action == "tap") {
            events.push_back({ms, true, code});
            events.push_back({ms + 50, false, code});
        } else {
            events.push_back({ms, action == "down", code});
        }
    }
    std::stable_sort(events.begin(), events.end(), [](const auto &a, const auto &b) { return a.ms < b.ms; });
    return true;
}

std::vector<std::uint32_t> decode(std::vector<std::uint8_t> bytes) {
    while (!bytes.empty() && bytes.back() == 0) {
        bytes.pop_back();
    }
    auto convert = [](const std::uint8_t *data, std::size_t size, std::vector<std::uint32_t> &out) {
        CFStringRef text = CFStringCreateWithBytes(kCFAllocatorDefault, data, static_cast<CFIndex>(size),
                                                   kCFStringEncodingGB_18030_2000, false);
        if (text == nullptr) {
            return false;
        }
        const CFIndex length = CFStringGetLength(text);
        CFIndex used = 0;
        CFStringGetBytes(text, CFRangeMake(0, length), kCFStringEncodingUTF32LE, 0, false, nullptr, 0, &used);
        std::vector<std::uint32_t> units(static_cast<std::size_t>(used) / 4);
        CFStringGetBytes(text, CFRangeMake(0, length), kCFStringEncodingUTF32LE, 0, false,
                         reinterpret_cast<UInt8 *>(units.data()), used, &used);
        CFRelease(text);
        out.insert(out.end(), units.begin(), units.end());
        return true;
    };
    std::vector<std::uint32_t> result;
    if (convert(bytes.data(), bytes.size(), result)) {
        return result;
    }
    result.clear();
    for (std::size_t i = 0; i < bytes.size();) {
        if (bytes[i] < 0x80) {
            result.push_back(bytes[i]);
            ++i;
            continue;
        }
        if (i + 1 < bytes.size()) {
            convert(&bytes[i], 2, result);
        }
        i += 2;
    }
    return result;
}

std::array<std::uint16_t, 16> glyphRows(std::uint32_t codepoint) {
    std::array<std::uint16_t, 16> rows{};
    const std::uint16_t mask = codepoint < 0x80 ? 0xff00 : 0xffff;
    for (std::size_t r = 1; r < 15; ++r) {
        const std::uint64_t h = fnv(&codepoint, sizeof codepoint, 1469598103934665603ull + r);
        rows[r] = static_cast<std::uint16_t>(h & h >> 17) & mask;
    }
    return rows;
}

class VirtualTime final : public swiftpal::engine::TimeSource {
public:
    VirtualTime(std::vector<InputEvent> events, std::int64_t untilMs, std::ostream &trace, std::string dumpDir,
                std::int64_t dumpFrom, std::int64_t dumpTo)
        : events_(std::move(events)), until_(untilMs * 1'000'000), trace_(trace), dumpDir_(std::move(dumpDir)),
          dumpFrom_(dumpFrom), dumpTo_(dumpTo), frame_(Engine::kBufferPixels) {}

    void attach(Engine *engine) { engine_ = engine; }

    std::chrono::nanoseconds now() override { return std::chrono::nanoseconds(now_); }

    void sleep(std::chrono::nanoseconds duration) override {
        capture();
        now_ += std::max<std::int64_t>(0, duration.count());
        renderAudio();
        while (next_ < events_.size() && events_[next_].ms * 1'000'000 <= now_) {
            const InputEvent &e = events_[next_++];
            if (e.down) {
                engine_->keyDown(e.key);
            } else {
                engine_->keyUp(e.key);
            }
        }
        if (now_ >= until_) {
            engine_->requestStop();
        }
    }

    void finish() {
        capture();
        if (audioFilled_ > 0) {
            trace_ << "audio " << audioSecond_ << ' ' << hex(audioHash_) << '\n';
        }
    }

    std::int64_t nowMs() const { return now_ / 1'000'000; }

private:
    void capture() {
        if (!engine_->copyFrame(frame_.data(), serial_)) {
            return;
        }
        const std::uint64_t hash = fnv(frame_.data(), frame_.size() * sizeof(std::uint32_t));
        if (hash == lastFrame_) {
            return;
        }
        lastFrame_ = hash;
        const std::int64_t ms = nowMs();
        trace_ << "frame " << ms << ' ' << hex(hash) << '\n';
        if (!dumpDir_.empty() && ms >= dumpFrom_ && ms <= dumpTo_) {
            dump(ms);
        }
    }

    void dump(std::int64_t ms) {
        const std::string path = dumpDir_ + "/frame_" + std::to_string(ms) + ".ppm";
        std::ofstream out(path, std::ios::binary);
        out << "P6\n320 200\n255\n";
        for (std::uint32_t pixel : frame_) {
            const char rgb[3] = {static_cast<char>(pixel >> 16), static_cast<char>(pixel >> 8),
                                 static_cast<char>(pixel)};
            out.write(rgb, 3);
        }
    }

    void renderAudio() {
        const int rate = Engine::audioRate();
        const int channels = Engine::audioChannels();
        const std::int64_t due = now_ * rate / 1'000'000'000;
        while (rendered_ < due) {
            const int frames = static_cast<int>(std::min<std::int64_t>({due - rendered_, 1024, rate - audioFilled_}));
            audio_.assign(static_cast<std::size_t>(frames * channels), 0.0f);
            engine_->renderAudio(audio_.data(), frames);
            audioHash_ = fnv(audio_.data(), audio_.size() * sizeof(float), audioHash_);
            rendered_ += frames;
            audioFilled_ += frames;
            if (audioFilled_ == rate) {
                trace_ << "audio " << audioSecond_ << ' ' << hex(audioHash_) << '\n';
                ++audioSecond_;
                audioFilled_ = 0;
                audioHash_ = 1469598103934665603ull;
            }
        }
    }

    std::vector<InputEvent> events_;
    std::size_t next_ = 0;
    std::int64_t now_ = 0;
    std::int64_t until_;
    std::ostream &trace_;
    std::string dumpDir_;
    std::int64_t dumpFrom_;
    std::int64_t dumpTo_;
    Engine *engine_ = nullptr;
    std::vector<std::uint32_t> frame_;
    std::uint64_t serial_ = 0;
    std::uint64_t lastFrame_ = 0;
    std::vector<float> audio_;
    std::int64_t rendered_ = 0;
    int audioFilled_ = 0;
    std::int64_t audioSecond_ = 0;
    std::uint64_t audioHash_ = 1469598103934665603ull;
};

int usage() {
    std::cerr << "Usage: engine_trace --game DIR --input FILE --until MS --save DIR [--seed N] [--out FILE]\n"
                 "                    [--plugins DIR] [--dump DIR --dump-from MS --dump-to MS]\n";
    return 2;
}

}

int main(int argc, char **argv) {
    std::string game, input, save, out, dumpDir, plugins = NXMPEG_PLUGIN_DIR;
    std::int64_t until = 0, dumpFrom = 0, dumpTo = -1;
    std::uint32_t seed = 1;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string flag = argv[i];
        const std::string value = argv[i + 1];
        if (flag == "--game") game = value;
        else if (flag == "--input") input = value;
        else if (flag == "--until") until = std::stoll(value);
        else if (flag == "--save") save = value;
        else if (flag == "--seed") seed = static_cast<std::uint32_t>(std::stoul(value));
        else if (flag == "--out") out = value;
        else if (flag == "--dump") dumpDir = value;
        else if (flag == "--plugins") plugins = value;
        else if (flag == "--dump-from") dumpFrom = std::stoll(value);
        else if (flag == "--dump-to") dumpTo = std::stoll(value);
        else return usage();
    }
    if (argc % 2 == 0 || game.empty() || input.empty() || save.empty() || until <= 0) {
        return usage();
    }
    std::vector<InputEvent> events;
    std::string error;
    if (!readInput(input, events, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    nx::load_plugins(plugins);
    auto data = swiftpal::resource::GameData::load(game, error);
    if (!data) {
        std::cerr << error << '\n';
        return 1;
    }
    std::error_code ec;
    std::filesystem::remove_all(save, ec);
    std::filesystem::create_directories(save, ec);
    std::ofstream file;
    if (!out.empty()) {
        file.open(out);
    }
    std::ostream &trace = out.empty() ? std::cout : file;

    VirtualTime time(std::move(events), until, trace, dumpDir, dumpFrom, dumpTo);
    Engine engine(std::move(*data), save, &time, seed);
    time.attach(&engine);

    std::set<std::uint32_t> used;
    for (std::uint32_t c = 0x20; c < 0x7f; ++c) {
        used.insert(c);
    }
    auto load = [&](std::size_t count, auto bytesOf, auto store) {
        for (std::size_t i = 0; i < count; ++i) {
            auto span = bytesOf(i);
            auto codepoints = decode(std::vector<std::uint8_t>(span.begin(), span.end()));
            used.insert(codepoints.begin(), codepoints.end());
            store(i, swiftpal::renderer::Text(codepoints.begin(), codepoints.end()));
        }
    };
    load(engine.data().messageCount(), [&](std::size_t i) { return engine.data().messageBytes(i); },
         [&](std::size_t i, swiftpal::renderer::Text text) { engine.setMessage(i, std::move(text)); });
    load(engine.data().wordCount(), [&](std::size_t i) { return engine.data().wordBytes(i); },
         [&](std::size_t i, swiftpal::renderer::Text text) { engine.setWord(i, std::move(text)); });
    for (std::uint32_t c : used) {
        const auto rows = glyphRows(c);
        engine.setGlyph(c, c < 0x80 ? 8 : 16, rows);
    }

    engine.start();
    while (!engine.finished()) {
        std::this_thread::sleep_for(1ms);
    }
    engine.stop();
    time.finish();

    std::vector<std::filesystem::path> saves;
    for (const auto &entry : std::filesystem::directory_iterator(save, ec)) {
        saves.push_back(entry.path());
    }
    std::sort(saves.begin(), saves.end());
    for (const auto &path : saves) {
        std::ifstream in(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        trace << "save " << path.filename().string() << ' ' << bytes.size() << ' ' << hex(fnv(bytes.data(), bytes.size()))
              << '\n';
    }
    trace << "end " << time.nowMs() << '\n';
    return 0;
}
