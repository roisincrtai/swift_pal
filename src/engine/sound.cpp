#include "game.hpp"

#include <cstdio>

namespace swiftpal::engine {

void Game::requestMusic(int number, bool loop) {
    if (number == activeMusic_) {
        return;
    }
    activeMusic_ = number;
    if (number <= 0 || !musicOption_) {
        mixer_.setMusic(nullptr);
        return;
    }
    char name[32];
    std::snprintf(name, sizeof name, "Musics/%03d.mid", number);
    const auto path = data_.file(name);
    mixer_.setMusic(path ? MusicStream::open(*path, loop) : nullptr);
}

void Game::setMusicOption(bool on) {
    if (on == musicOption_) {
        return;
    }
    musicOption_ = on;
    if (!on) {
        mixer_.setMusic(nullptr);
        return;
    }
    const int remembered = activeMusic_;
    activeMusic_ = -1;
    if (remembered != -1) {
        requestMusic(remembered, true);
    }
}

void Game::playSound(int number) {
    if (!soundOption_ || number <= 0 || static_cast<std::size_t>(number) >= data_.sounds().chunkCount()) {
        return;
    }
    auto &entry = soundCache_[number];
    if (!entry) {
        entry = std::make_shared<const SampleBuffer>(decodeSound(data_.sounds().chunk(static_cast<std::size_t>(number))));
    }
    mixer_.startVoice(entry);
}

}
