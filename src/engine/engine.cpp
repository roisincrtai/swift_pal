#include "engine.hpp"

#include "game.hpp"

namespace swiftpal::engine {

Engine::Engine(resource::GameData data, std::filesystem::path saveDirectory, TimeSource *time, std::uint32_t seed)
    : game_(std::make_unique<Game>(std::move(data), std::move(saveDirectory), time, seed)) {}

Engine::~Engine() {
    stop();
}

void Engine::setMessage(std::size_t index, renderer::Text text) {
    game_->setMessage(index, std::move(text));
}

void Engine::setWord(std::size_t index, renderer::Text text) {
    game_->setWord(index, std::move(text));
}

void Engine::setGlyph(char32_t codepoint, int width, std::span<const std::uint16_t> rows) {
    game_->setGlyph(codepoint, width, rows);
}

void Engine::start() {
    game_->start();
}

void Engine::requestStop() {
    game_->requestStop();
}

void Engine::stop() {
    game_->stop();
}

void Engine::keyDown(std::uint32_t key) {
    game_->input().keyDown(key);
}

void Engine::keyUp(std::uint32_t key) {
    game_->input().keyUp(key);
}

bool Engine::copyFrame(std::uint32_t *out, std::uint64_t &serial) {
    return game_->output().copy(out, serial);
}

const resource::GameData &Engine::data() const noexcept {
    return game_->data();
}

void Engine::renderAudio(float *out, int frames) {
    game_->mixer().render(out, frames);
}

int Engine::audioRate() {
    return Mixer::kRate;
}

int Engine::audioChannels() {
    return Mixer::kChannels;
}

bool Engine::finished() const {
    return game_->finished();
}

Game::Game(resource::GameData data, std::filesystem::path saveDirectory, TimeSource *time, std::uint32_t seed)
    : data_(std::move(data)), saveDirectory_(std::move(saveDirectory)), time_(time),
      frame_(static_cast<std::size_t>(renderer::Surface::kPixels)) {
    messages_.resize(data_.messageCount());
    words_.resize(data_.wordCount());
    const resource::ByteView ui = data_.data().chunk(9);
    uiSprite_ = resource::Sprite(resource::Bytes(ui.begin(), ui.end()));
    const resource::ByteView icon = data_.data().chunk(12);
    iconSprite_ = resource::Sprite(resource::Bytes(icon.begin(), icon.end()));
    std::error_code ec;
    std::filesystem::create_directories(saveDirectory_, ec);
    generator_.seed(seed);
}

Game::~Game() {
    stop();
}

void Game::setMessage(std::size_t index, Text text) {
    if (index < messages_.size()) {
        messages_[index] = std::move(text);
    }
}

void Game::setWord(std::size_t index, Text text) {
    if (index < words_.size()) {
        words_[index] = std::move(text);
    }
}

void Game::setGlyph(char32_t codepoint, int width, std::span<const std::uint16_t> rows) {
    glyphs_.set(codepoint, width, rows);
}

void Game::start() {
    if (thread_.joinable()) {
        return;
    }
    stopRequested_ = false;
    finished_ = false;
    thread_ = std::thread([this] { run(); });
}

void Game::requestStop() {
    stopRequested_ = true;
}

void Game::stop() {
    requestStop();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void Game::run() {
    EngineClock::use(time_);
    try {
        while (!stopRequested_.load()) {
            gameCycle();
            if (quitRequest_) {
                break;
            }
        }
    } catch (const StopRequested &) {
    }
    finished_ = true;
}

}
