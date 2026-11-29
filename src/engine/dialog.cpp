#include "game.hpp"

#include "engine.hpp"

#include <algorithm>

namespace swiftpal::engine {

void Game::resetDialog() {
    dialog_ = DialogState{};
}

namespace {

int readValue(const Text &text, std::size_t &i) {
    int value = 0;
    for (int n = 0; n < 2 && i < text.size(); ++n) {
        const char32_t c = text[i];
        if (c < U'0' || c > U'9') {
            break;
        }
        value = value * 10 + static_cast<int>(c - U'0');
        ++i;
    }
    return value;
}

int toggled(int current, int color) {
    return current == color ? 0x4f : color;
}

}

void Game::beginDialog(Placement placement, int color, int face, int movie) {
    dialog_.icon = 0;
    dialog_.iconX = 0;
    dialog_.iconY = 0;
    dialog_.line = 0;
    dialog_.titleX = 12;
    dialog_.titleY = 8;
    dialog_.skip = false;
    const int c = color & 0xff;
    if (c != 0) {
        dialog_.color = c;
    }
    if (movie != 0 && face != 0) {
        savedScreen_ = canvas_;
        dialog_.movie = true;
    }
    resource::RleBitmap portrait;
    if (face > 0 && static_cast<std::size_t>(face) < data_.rgm().chunkCount()) {
        portrait = resource::RleBitmap(data_.rgm().chunk(static_cast<std::size_t>(face)));
    }
    switch (placement) {
    case Placement::Top:
        if (portrait.valid()) {
            canvas_.blit(portrait, std::max(0, 48 - portrait.width() / 2), std::max(0, 55 - portrait.height() / 2));
            present();
        }
        dialog_.titleX = face > 0 ? 80 : 12;
        dialog_.titleY = 8;
        dialog_.textX = face > 0 ? 96 : 44;
        dialog_.textY = 26;
        break;
    case Placement::Middle:
        dialog_.titleX = 12;
        dialog_.titleY = 8;
        dialog_.textX = 80;
        dialog_.textY = 40;
        break;
    case Placement::Bottom:
        if (portrait.valid()) {
            canvas_.blit(portrait, 270 - portrait.width() / 2, 144 - portrait.height() / 2);
            present();
        }
        dialog_.titleX = face > 0 ? 4 : 12;
        dialog_.titleY = 108;
        dialog_.textX = face > 0 ? 20 : 44;
        dialog_.textY = 126;
        break;
    case Placement::MiddleBox:
        dialog_.titleX = 12;
        dialog_.titleY = 8;
        dialog_.textX = 160;
        dialog_.textY = 40;
        break;
    }
    dialog_.placement = placement;
}

int Game::layoutLine(const Text &text, int x, int y, bool windowed) {
    std::size_t i = 0;
    while (i < text.size()) {
        char32_t c = text[i++];
        switch (c) {
        case U'-':
            dialog_.color = toggled(dialog_.color, 0x8d);
            continue;
        case U'\'':
            dialog_.color = toggled(dialog_.color, 0x1a);
            continue;
        case U'@':
            dialog_.color = toggled(dialog_.color, 0x17);
            continue;
        case U'"':
            if (!windowed) {
                dialog_.color = toggled(dialog_.color, 0x2d);
            }
            continue;
        case U'$': {
            std::size_t j = i;
            const int v = readValue(text, j);
            dialog_.characterDelay = v * 10 / 7;
            i = std::min(text.size(), i + 2);
            continue;
        }
        case U'~': {
            const int v = readValue(text, i);
            if (windowed) {
                return x;
            }
            if (dialog_.skip) {
                present();
            }
            sleepMs(v * 80 / 7);
            dialog_.line = -1;
            dialog_.skip = false;
            return x;
        }
        case U')':
            dialog_.icon = 1;
            continue;
        case U'(':
            dialog_.icon = 2;
            continue;
        case U'\\':
            if (i >= text.size()) {
                return x;
            }
            c = text[i++];
            break;
        default:
            break;
        }
        if (windowed) {
            const int color = dialog_.color == 0x4f ? 0 : dialog_.color;
            x += glyphs_.draw(canvas_, c, x, y, static_cast<std::uint8_t>(color), false);
            continue;
        }
        x += glyphs_.draw(canvas_, c, x, y, static_cast<std::uint8_t>(dialog_.color), true);
        if (!dialog_.skip) {
            present();
            clearPresses();
            sleepMs(dialog_.characterDelay * 8);
            if (peekPresses() & (KeySearch | KeyMenu)) {
                dialog_.skip = true;
            }
        }
    }
    return x;
}

void Game::showMessage(int index) {
    clearPresses();
    dialog_.icon = 0;
    const Text &text = message(index);
    if (text.empty()) {
        return;
    }
    if (dialog_.line > 3) {
        dialogKeyWait(0);
        dialog_.line = 0;
        canvas_ = savedScreen_;
        present();
    }
    if (dialog_.placement == Placement::MiddleBox) {
        int u = 0;
        for (char32_t c : text) {
            u += glyphs_.advance(c) / 8;
        }
        const int boxX = dialog_.textX - 4 * u;
        const int boxY = dialog_.textY;
        const renderer::Surface saved = canvas_;
        drawSingleLineBox(boxX, boxY, (u + 1) / 2);
        layoutLine(text, boxX + 8 + 4 * (u % 2), boxY + 10, true);
        present();
        dialogKeyWait(1.4);
        canvas_ = saved;
        present();
        endDialog();
        return;
    }
    const char32_t last = text.back();
    if (dialog_.line == 0 && dialog_.placement != Placement::Middle &&
        (last == U'\uFF1A' || last == U'\u2236' || last == U':')) {
        drawText(text, dialog_.titleX, dialog_.titleY, 0x8c, true);
        present();
        return;
    }
    if (!dialog_.movie && dialog_.line == 0) {
        savedScreen_ = canvas_;
    }
    const int y = dialog_.textY + 18 * dialog_.line;
    const int x = layoutLine(text, dialog_.textX, y, false);
    if (dialog_.skip) {
        present();
    }
    dialog_.iconX = x;
    dialog_.iconY = y;
    ++dialog_.line;
}

void Game::dialogKeyWait(double limit) {
    const bool animated = dialog_.placement == Placement::Top || dialog_.placement == Placement::Bottom;
    if (animated) {
        const resource::RleBitmap icon = iconSprite_.frame(dialog_.icon);
        if (icon.valid()) {
            canvas_.blit(icon, dialog_.iconX, dialog_.iconY);
            present();
        }
    }
    resource::Palette working = basePalette_;
    const Nanos start = now();
    clearPresses();
    for (;;) {
        sleepMs(100);
        if (animated) {
            const resource::Color first = working[0xf9];
            for (int i = 0xf9; i < 0xfe; ++i) {
                working[static_cast<std::size_t>(i)] = working[static_cast<std::size_t>(i + 1)];
            }
            working[0xfe] = first;
            displayPalette_ = working;
            present();
        }
        const double elapsed = static_cast<double>(now() - start) / 1'000'000'000.0;
        if ((limit > 0 && elapsed > limit) || peekPresses() != 0) {
            break;
        }
    }
    if (animated) {
        displayPalette_ = basePalette_;
        present();
    }
    clearPresses();
    dialog_.skip = false;
}

void Game::clearDialog(bool wait) {
    if (dialog_.line > 0 && wait) {
        dialogKeyWait(0);
    }
    dialog_.line = 0;
    if (dialog_.placement == Placement::Middle) {
        dialog_.titleX = 12;
        dialog_.titleY = 8;
        dialog_.textX = 44;
        dialog_.textY = 26;
        dialog_.color = 0x4f;
        dialog_.placement = Placement::Top;
    }
}

void Game::endDialog() {
    clearDialog(true);
    dialog_.titleX = 12;
    dialog_.titleY = 8;
    dialog_.textX = 44;
    dialog_.textY = 26;
    dialog_.color = 0x4f;
    dialog_.placement = Placement::Top;
    dialog_.skip = false;
    dialog_.movie = false;
}

}
