#pragma once

#include "clock.hpp"
#include "font.hpp"
#include "gamedata.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <span>

namespace swiftpal::engine {

enum Key : std::uint32_t {
    KeyUp = 1u << 0,
    KeyDown = 1u << 1,
    KeyLeft = 1u << 2,
    KeyRight = 1u << 3,
    KeySearch = 1u << 4,
    KeyMenu = 1u << 5
};

class Game;

class Engine {
public:
    static constexpr int kBufferPixels = 320 * 200;

    Engine(resource::GameData data, std::filesystem::path saveDirectory, TimeSource *time = nullptr,
           std::uint32_t seed = std::random_device{}());
    ~Engine();

    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    void setMessage(std::size_t index, renderer::Text text);
    void setWord(std::size_t index, renderer::Text text);
    void setGlyph(char32_t codepoint, int width, std::span<const std::uint16_t> rows);

    void start();
    void requestStop();
    void stop();

    void keyDown(std::uint32_t key);
    void keyUp(std::uint32_t key);

    bool copyFrame(std::uint32_t *out, std::uint64_t &serial);
    const resource::GameData &data() const noexcept;

    void renderAudio(float *out, int frames);
    static int audioRate();
    static int audioChannels();

    bool finished() const;

private:
    std::unique_ptr<Game> game_;
};

}
