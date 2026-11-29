#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

class GameHost {
public:
    static GameHost open(const char *gameDirectory, const char *saveDirectory, const char *pluginDirectory);

    static int screenWidth() { return 320; }
    static int screenHeight() { return 200; }

    bool isValid() const;
    std::size_t copyError(char *out, std::size_t capacity) const;

    std::size_t messageCount() const;
    std::size_t copyMessage(std::size_t index, std::uint8_t *out, std::size_t capacity) const;
    void setMessage(std::size_t index, const std::uint32_t *codepoints, std::size_t count) const;

    std::size_t wordCount() const;
    std::size_t copyWord(std::size_t index, std::uint8_t *out, std::size_t capacity) const;
    void setWord(std::size_t index, const std::uint32_t *codepoints, std::size_t count) const;

    void setGlyph(std::uint32_t codepoint, int width, const std::uint16_t *rows) const;

    void start() const;
    void stop() const;

    void keyDown(std::uint32_t key) const;
    void keyUp(std::uint32_t key) const;

    bool copyFrame(std::uint32_t *out) const;
    bool finished() const;

    void renderAudio(float *out, int frames) const;
    static int audioRate();
    static int audioChannels();

private:
    struct State;
    std::shared_ptr<State> state_;
};
