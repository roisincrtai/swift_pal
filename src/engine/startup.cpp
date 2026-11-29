#include "game.hpp"

#include "engine.hpp"

#include <algorithm>
#include <cmath>

namespace swiftpal::engine {

void Game::gameCycle() {
    restartRequest_ = false;
    playVideo("1.avi");
    titleScreen();
    const int choice = openingMenu();
    if (choice == 0 || !loadGame(choice)) {
        newGame();
    }
    mainLoop();
}

void Game::titleScreen() {
    if (playVideo("2.avi")) {
        return;
    }
    auto upperBytes = data_.decompressed(data_.fbp(), 3);
    auto lowerBytes = data_.decompressed(data_.fbp(), 4);
    auto titleBytes = data_.decompressed(data_.mgo(), 0x47);
    auto craneBytes = data_.decompressed(data_.mgo(), 0x49);
    auto palette = data_.palette(1, false);
    if (!upperBytes || !lowerBytes || !titleBytes || !craneBytes || !palette) {
        return;
    }
    renderer::Surface upper;
    renderer::Surface lower;
    upper.blitRaw(*upperBytes);
    lower.blitRaw(*lowerBytes);
    const resource::Sprite titleSprite(std::move(*titleBytes));
    const resource::Sprite craneSprite(std::move(*craneBytes));
    const resource::RleBitmap title = titleSprite.frame(0);

    struct Crane {
        int x = 0;
        int y = 0;
        int frame = 0;
    };
    std::array<Crane, 9> cranes;
    for (Crane &crane : cranes) {
        crane.x = random(300, 600);
        crane.y = random(0, 80);
        crane.frame = random(0, 8);
    }

    basePalette_ = *palette;
    requestMusic(5, true);
    clearPresses();
    const Nanos start = now();
    int scroll = 200;
    int tick = 0;
    int revealed = 0;
    bool finishing = false;
    for (;;) {
        const double elapsed = static_cast<double>(now() - start) / 1'000'000.0;
        const int level = finishing ? 64 : std::min(64, static_cast<int>(std::trunc(elapsed / 15000.0 * 64.0)));
        displayPalette_ = scaledPalette(basePalette_, level);
        if (scroll > 1) {
            --scroll;
        }
        canvas_.copyRows(upper, scroll, 0, 200 - scroll);
        canvas_.copyRows(lower, 0, 200 - scroll, scroll);
        for (Crane &crane : cranes) {
            crane.frame = (crane.frame + tick % 2) % 8;
            if (scroll > 1 && scroll % 2 == 1) {
                ++crane.y;
            }
            canvas_.blit(craneSprite.frame(crane.frame), crane.x, crane.y);
            --crane.x;
        }
        ++tick;
        if (title.valid()) {
            revealed = finishing ? title.height() : std::min(title.height(), revealed + 1);
            renderer::Surface copy = canvas_;
            copy.blit(title, 255, 10);
            canvas_.copyRows(copy, 10, 10, revealed);
        }
        present();
        if (finishing) {
            sleepMs(500);
            break;
        }
        if (takePresses() & (KeySearch | KeyMenu)) {
            finishing = true;
            continue;
        }
        waitUntil(now() + 85'000'000);
        if (elapsed > 30000.0) {
            finishing = true;
        }
    }
    fadeOut(1);
}

int Game::openingMenu() {
    if (auto background = data_.decompressed(data_.fbp(), 2)) {
        canvas_.blitRaw(*background);
    }
    requestMusic(4, true);
    fadeIn(0, false, 1);
    MenuEntry entries[2];
    for (int i = 0; i < 2; ++i) {
        const int index = 7 + i;
        const int units = textWidth(word(index)) / 16;
        entries[i] = {index, units > 4 ? 125 - (units - 4) * 8 : 125, i == 0 ? 95 : 112};
    }
    int initial = 0;
    for (;;) {
        if (selectFromList(entries, initial, false) == 0) {
            requestMusic(0, false);
            fadeOut(1);
            playVideo("3.avi");
            return 0;
        }
        const std::optional<int> slot = chooseSlot(rememberedSlot_);
        if (slot && slotExists(*slot)) {
            rememberedSlot_ = *slot;
            requestMusic(0, false);
            fadeOut(1);
            return *slot;
        }
        initial = 1;
    }
}

std::optional<int> Game::chooseSlot(int initial) {
    const renderer::Surface saved = canvas_;
    static constexpr int kSlotWords[] = {43, 44, 45, 46, 47};
    const int columns = menuColumns(kSlotWords) + 2;
    drawFramedBox(195, 7, 4, columns);
    static const Text star = {U'*'};
    MenuEntry entries[5];
    for (int slot = 1; slot <= 5; ++slot) {
        const int y = 20 + 18 * (slot - 1);
        if (slotExists(slot)) {
            drawText(star, 208 + 16 * (columns + 1) - 4, y, 0xbb, true);
        }
        entries[slot - 1] = {42 + slot, 208, y};
    }
    const int choice = selectFromList(entries, std::clamp(initial, 1, 5) - 1, true);
    canvas_ = saved;
    present();
    if (choice < 0) {
        return std::nullopt;
    }
    return choice + 1;
}

}
