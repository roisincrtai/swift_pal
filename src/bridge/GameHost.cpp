#include "GameHost.hpp"

#include "engine.hpp"

#include "libnxutil/plugin.hpp"

#include <algorithm>
#include <cstring>
#include <string>

struct GameHost::State {
    std::unique_ptr<swiftpal::engine::Engine> engine;
    std::string error;
    std::uint64_t serial = 0;
};

namespace {

std::size_t copyBytes(swiftpal::resource::ByteView bytes, std::uint8_t *out, std::size_t capacity) {
    if (out != nullptr) {
        std::memcpy(out, bytes.data(), std::min(capacity, bytes.size()));
    }
    return bytes.size();
}

swiftpal::renderer::Text makeText(const std::uint32_t *codepoints, std::size_t count) {
    swiftpal::renderer::Text text(count);
    for (std::size_t i = 0; i < count; ++i) {
        text[i] = static_cast<char32_t>(codepoints[i]);
    }
    return text;
}

}

GameHost GameHost::open(const char *gameDirectory, const char *saveDirectory, const char *pluginDirectory) {
    GameHost host;
    host.state_ = std::make_shared<State>();
    if (pluginDirectory != nullptr) {
        nx::load_plugins(pluginDirectory);
    }
    if (gameDirectory == nullptr || saveDirectory == nullptr) {
        host.state_->error = "no game directory";
        return host;
    }
    std::string error;
    auto data = swiftpal::resource::GameData::load(gameDirectory, error);
    if (!data) {
        host.state_->error = error;
        return host;
    }
    host.state_->engine = std::make_unique<swiftpal::engine::Engine>(std::move(*data), saveDirectory);
    return host;
}

bool GameHost::isValid() const {
    return state_ && state_->engine;
}

std::size_t GameHost::copyError(char *out, std::size_t capacity) const {
    const std::string &error = state_ ? state_->error : std::string();
    if (out != nullptr && capacity > 0) {
        const std::size_t n = std::min(capacity - 1, error.size());
        std::memcpy(out, error.data(), n);
        out[n] = 0;
    }
    return error.size();
}

std::size_t GameHost::messageCount() const {
    return isValid() ? state_->engine->data().messageCount() : 0;
}

std::size_t GameHost::copyMessage(std::size_t index, std::uint8_t *out, std::size_t capacity) const {
    return isValid() ? copyBytes(state_->engine->data().messageBytes(index), out, capacity) : 0;
}

void GameHost::setMessage(std::size_t index, const std::uint32_t *codepoints, std::size_t count) const {
    if (isValid()) {
        state_->engine->setMessage(index, makeText(codepoints, count));
    }
}

std::size_t GameHost::wordCount() const {
    return isValid() ? state_->engine->data().wordCount() : 0;
}

std::size_t GameHost::copyWord(std::size_t index, std::uint8_t *out, std::size_t capacity) const {
    return isValid() ? copyBytes(state_->engine->data().wordBytes(index), out, capacity) : 0;
}

void GameHost::setWord(std::size_t index, const std::uint32_t *codepoints, std::size_t count) const {
    if (isValid()) {
        state_->engine->setWord(index, makeText(codepoints, count));
    }
}

void GameHost::setGlyph(std::uint32_t codepoint, int width, const std::uint16_t *rows) const {
    if (isValid() && rows != nullptr) {
        state_->engine->setGlyph(static_cast<char32_t>(codepoint), width,
                                 std::span<const std::uint16_t>(rows, swiftpal::renderer::GlyphTable::kHeight));
    }
}

void GameHost::start() const {
    if (isValid()) {
        state_->engine->start();
    }
}

void GameHost::stop() const {
    if (isValid()) {
        state_->engine->stop();
    }
}

void GameHost::keyDown(std::uint32_t key) const {
    if (isValid()) {
        state_->engine->keyDown(key);
    }
}

void GameHost::keyUp(std::uint32_t key) const {
    if (isValid()) {
        state_->engine->keyUp(key);
    }
}

bool GameHost::finished() const {
    return isValid() && state_->engine->finished();
}

bool GameHost::copyFrame(std::uint32_t *out) const {
    return isValid() && out != nullptr && state_->engine->copyFrame(out, state_->serial);
}

void GameHost::renderAudio(float *out, int frames) const {
    if (isValid() && out != nullptr && frames > 0) {
        state_->engine->renderAudio(out, frames);
    }
}

int GameHost::audioRate() {
    return swiftpal::engine::Engine::audioRate();
}

int GameHost::audioChannels() {
    return swiftpal::engine::Engine::audioChannels();
}
