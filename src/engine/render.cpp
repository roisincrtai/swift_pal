#include "game.hpp"

#include <algorithm>

namespace swiftpal::engine {

namespace {

struct DrawEntry {
    resource::RleBitmap bitmap;
    int x = 0;
    int key = 0;
    int lift = 0;
};

int s16(int value) {
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(value));
}

void addOverlaps(std::vector<DrawEntry> &list, const resource::TileMap &map, const DrawEntry &entry, int cameraX,
                 int cameraY) {
    const int w = entry.bitmap.width();
    const int h = entry.bitmap.height();
    const int sx = cameraX + entry.x - entry.lift / 2;
    const int sy = cameraY + entry.key - entry.lift;
    const int sh = sx % 32 != 0 ? 1 : 0;
    const int firstColumn = (sx - w / 2) / 32;
    const int lastColumn = (sx + w / 2) / 32;
    for (int ty = (sy - h - 15) / 16; ty <= sy / 16; ++ty) {
        for (int tx = firstColumn; tx <= lastColumn; ++tx) {
            const int candidates[5][3] = {
                {tx, ty, sh},
                {tx - 1, ty, sh},
                {sh == 1 ? tx : tx - 1, sh == 1 ? ty + 1 : ty, 1 - sh},
                {tx + 1, ty, sh},
                {sh == 1 ? tx + 1 : tx, sh == 1 ? ty + 1 : ty, 1 - sh},
            };
            for (int c = tx == firstColumn ? 0 : 3; c < 5; ++c) {
                const int dx = candidates[c][0];
                const int dy = candidates[c][1];
                const int dh = candidates[c][2];
                for (int layer = 0; layer < 2; ++layer) {
                    const resource::RleBitmap tile = map.tile(dx, dy, dh, layer);
                    const int th = map.height(dx, dy, dh, layer);
                    if (tile.valid() && th > 0 && (dy + th) * 16 + dh * 8 >= sy) {
                        list.push_back({tile, dx * 32 + dh * 16 - 16 - cameraX,
                                        dy * 16 + dh * 8 + 7 + layer + th * 8 - cameraY, th * 8 + layer});
                    }
                }
            }
        }
    }
}

}

void Game::compose() {
    drawMapLayer(0);
    drawMapLayer(1);
    applyWave();
    drawSprites();
    if (fadeInPending_) {
        present();
        fadeIn(state_.scenePalette, state_.night, 1);
        fadeInPending_ = false;
    }
}

void Game::drawMapLayer(int layer) {
    if (!map_) {
        canvas_.fill(0);
        return;
    }
    const int vx = state_.cameraX;
    const int vy = state_.cameraY;
    for (int y = vy / 16 - 1; y < (vy + 200) / 16 + 2; ++y) {
        for (int half = 0; half < 2; ++half) {
            for (int x = vx / 32 - 1; x < (vx + 320) / 32 + 2; ++x) {
                resource::RleBitmap tile = map_->tile(x, y, half, layer);
                if (!tile.valid()) {
                    if (layer == 1) {
                        continue;
                    }
                    tile = map_->tile(0, 0, 0, 0);
                    if (!tile.valid()) {
                        continue;
                    }
                }
                canvas_.blit(tile, x * 32 + half * 16 - 16 - vx, y * 16 + half * 8 - 8 - vy);
            }
        }
    }
}

void Game::applyWave() {
    state_.waveStrength += state_.waveDrift;
    if (state_.waveStrength == 0 || state_.waveStrength >= 256) {
        state_.waveStrength = 0;
        state_.waveDrift = 0;
        return;
    }
    int table[32];
    int a = 0;
    int b = 68;
    for (int i = 0; i < 16; ++i) {
        b -= 8;
        a += b;
        table[i] = a * state_.waveStrength / 256;
        table[i + 16] = 320 - table[i];
    }
    for (int y = 0; y < renderer::Surface::kHeight; ++y) {
        canvas_.shiftRow(y, table[(wavePhase_ + y) % 32]);
    }
    wavePhase_ = (wavePhase_ + 1) % 32;
}

void Game::drawSprites() {
    if (!map_) {
        return;
    }
    const int vx = state_.cameraX;
    const int vy = state_.cameraY;
    std::vector<DrawEntry> list;
    const int partyCount = state_.lastMember + state_.followers;
    for (int i = 0; i <= partyCount && i < kPartySlots; ++i) {
        const PartySlot &slot = state_.slots[static_cast<std::size_t>(i)];
        const resource::RleBitmap bitmap = partySprites_[static_cast<std::size_t>(i)].frame(slot.frame);
        if (!bitmap.valid()) {
            continue;
        }
        const DrawEntry entry{bitmap, slot.x - bitmap.width() / 2, slot.y + state_.elevation + 10,
                              state_.elevation + 6};
        list.push_back(entry);
        addOverlaps(list, *map_, entry, vx, vy);
    }
    const ObjectRange range = sceneObjects();
    for (int n = range.first + 1; n <= range.last; ++n) {
        const resource::EventObject &e = object(n);
        if (e.state <= 0 || e.vanishTime > 0) {
            continue;
        }
        const resource::Sprite *sprite = objectSprite(n);
        if (sprite == nullptr) {
            continue;
        }
        int frame = e.currentFrame;
        if (e.spriteFrames == 3) {
            if (frame == 2) {
                frame = 0;
            } else if (frame == 3) {
                frame = 2;
            }
        }
        const resource::RleBitmap bitmap = sprite->frame(e.direction * e.spriteFrames + frame);
        if (!bitmap.valid()) {
            continue;
        }
        const int w = bitmap.width();
        const int h = bitmap.height();
        const int x = s16(e.x) - vx - w / 2;
        if (x >= 320 || x < -w) {
            continue;
        }
        const int key = s16(e.y) - vy + e.layer * 8 + 9;
        const int top = key - h - e.layer * 8 + 2;
        if (top >= 200 || top < -h) {
            continue;
        }
        const DrawEntry entry{bitmap, x, key, e.layer * 8 + 2};
        list.push_back(entry);
        addOverlaps(list, *map_, entry, vx, vy);
    }
    std::stable_sort(list.begin(), list.end(), [](const DrawEntry &a, const DrawEntry &b) { return a.key < b.key; });
    for (const DrawEntry &entry : list) {
        canvas_.blit(entry.bitmap, entry.x, entry.key - entry.bitmap.height() - entry.lift);
    }
}

}
