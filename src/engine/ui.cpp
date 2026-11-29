#include "game.hpp"

#include "engine.hpp"

#include <algorithm>

namespace swiftpal::engine {

const Text &Game::word(int index) const {
    static const Text empty;
    return index >= 0 && index < static_cast<int>(words_.size()) ? words_[static_cast<std::size_t>(index)] : empty;
}

const Text &Game::message(int index) const {
    static const Text empty;
    return index >= 0 && index < static_cast<int>(messages_.size()) ? messages_[static_cast<std::size_t>(index)]
                                                                     : empty;
}

int Game::drawText(std::span<const char32_t> text, int x, int y, int color, bool shadow) {
    return glyphs_.draw(canvas_, text, x, y, static_cast<std::uint8_t>(color), shadow);
}

void Game::drawFramedBox(int x, int y, int rows, int columns) {
    int py = y;
    for (int gridRow = 0; gridRow < rows + 2; ++gridRow) {
        const int r = gridRow == 0 ? 0 : gridRow == rows + 1 ? 2 : 1;
        int px = x;
        for (int gridColumn = 0; gridColumn < columns + 2; ++gridColumn) {
            const int c = gridColumn == 0 ? 0 : gridColumn == columns + 1 ? 2 : 1;
            const resource::RleBitmap piece = uiSprite_.frame(3 * r + c);
            canvas_.blitShadow(piece, px + 6, py + 6);
            canvas_.blit(piece, px, py);
            px += piece.width();
        }
        py += uiSprite_.frame(3 * r).height();
    }
}

void Game::drawSingleLineBox(int x, int y, int length) {
    std::vector<resource::RleBitmap> pieces;
    pieces.push_back(uiSprite_.frame(44));
    for (int i = 0; i < length; ++i) {
        pieces.push_back(uiSprite_.frame(45));
    }
    pieces.push_back(uiSprite_.frame(46));
    int px = x;
    for (const auto &piece : pieces) {
        canvas_.blitShadow(piece, px + 6, y + 6);
        px += piece.width();
    }
    px = x;
    for (const auto &piece : pieces) {
        canvas_.blit(piece, px, y);
        px += piece.width();
    }
}

int Game::menuColumns(std::span<const int> words) const {
    int widest = 0;
    for (int index : words) {
        widest = std::max(widest, textWidth(word(index)));
    }
    return std::max(1, (widest + 15) / 16 - 1);
}

int Game::highlightColor(Nanos entered) const {
    const Nanos elapsed = (now() - entered) / 1'000'000;
    return 0xf9 + static_cast<int>((elapsed / 100) % 6);
}

int Game::selectFromList(std::span<const MenuEntry> entries, int initial, bool cancelAllowed) {
    const int count = static_cast<int>(entries.size());
    clearPresses();
    const Nanos entered = now();
    int current = initial;
    for (;;) {
        const int highlight = highlightColor(entered);
        for (int i = 0; i < count; ++i) {
            const MenuEntry &entry = entries[static_cast<std::size_t>(i)];
            drawText(word(entry.word), entry.x, entry.y, i == current ? highlight : 0x4f, true);
        }
        present();
        sleepMs(40);
        const std::uint32_t pressed = takePresses();
        if (pressed & (KeyDown | KeyRight)) {
            current = (current + 1) % count;
        } else if (pressed & (KeyUp | KeyLeft)) {
            current = (current + count - 1) % count;
        } else if (pressed & KeySearch) {
            return current;
        } else if (cancelAllowed && (pressed & KeyMenu)) {
            return -1;
        }
    }
}

bool Game::confirmYesNo() {
    const renderer::Surface saved = canvas_;
    const int widest = std::max(textWidth(word(19)), textWidth(word(20)));
    const int columns = std::max(1, (widest + 15) / 16);
    const int offset = 16 * (columns + 3);
    drawFramedBox(130, 100, 1, columns);
    drawFramedBox(130 + offset, 100, 1, columns);
    const MenuEntry entries[] = {{19, 146, 110}, {20, 146 + offset, 110}};
    const int choice = selectFromList(entries, 0, true);
    canvas_ = saved;
    present();
    return choice == 1;
}

}
