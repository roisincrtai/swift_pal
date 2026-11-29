#include "game.hpp"

#include <algorithm>
#include <cmath>

namespace swiftpal::engine {

resource::Palette scaledPalette(const resource::Palette &palette, int level) {
    resource::Palette out;
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].r = static_cast<std::uint8_t>(palette[i].r * level / 64);
        out[i].g = static_cast<std::uint8_t>(palette[i].g * level / 64);
        out[i].b = static_cast<std::uint8_t>(palette[i].b * level / 64);
    }
    return out;
}

namespace {

int fadeLevel(Nanos elapsed, int delay) {
    const double ms = static_cast<double>(elapsed) / 1'000'000.0;
    return static_cast<int>(std::trunc(ms / (600.0 * delay) * 64.0));
}

}

void Game::installPalette(int index, bool night) {
    if (auto palette = data_.palette(index, night)) {
        basePalette_ = *palette;
        displayPalette_ = *palette;
    }
}

void Game::fadeOut(int delay) {
    delay = std::max(1, delay);
    const resource::Palette start = displayPalette_;
    const Nanos begin = now();
    for (;;) {
        const int level = std::max(0, 64 - fadeLevel(now() - begin, delay));
        displayPalette_ = scaledPalette(start, level);
        present();
        if (level == 0) {
            break;
        }
        sleepMs(10);
    }
}

void Game::fadeIn(int index, bool night, int delay) {
    delay = std::max(1, delay);
    auto palette = data_.palette(index, night);
    if (!palette) {
        return;
    }
    basePalette_ = *palette;
    const Nanos begin = now();
    for (;;) {
        const int level = std::min(64, fadeLevel(now() - begin, delay));
        displayPalette_ = scaledPalette(basePalette_, level);
        present();
        if (level == 64) {
            break;
        }
        sleepMs(10);
    }
    displayPalette_ = basePalette_;
    present();
}

void Game::fadeColor(int delay, int color, bool fromColor) {
    delay = std::max(1, delay);
    const resource::Palette target = basePalette_;
    const resource::Color solid = target[static_cast<std::size_t>(color & 0xff)];
    for (int step = 0; step <= 64; ++step) {
        const int t = fromColor ? step : 64 - step;
        for (std::size_t i = 0; i < displayPalette_.size(); ++i) {
            displayPalette_[i].r = static_cast<std::uint8_t>((solid.r * (64 - t) + target[i].r * t) / 64);
            displayPalette_[i].g = static_cast<std::uint8_t>((solid.g * (64 - t) + target[i].g * t) / 64);
            displayPalette_[i].b = static_cast<std::uint8_t>((solid.b * (64 - t) + target[i].b * t) / 64);
        }
        present();
        sleepMs(delay * 10);
    }
}

}
