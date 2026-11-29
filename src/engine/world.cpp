#include "game.hpp"

#include "engine.hpp"

#include <algorithm>
#include <cstdlib>

namespace swiftpal::engine {

void Game::mainLoop() {
    Nanos deadline = now();
    while (!restartRequest_ && !quitRequest_) {
        resourceStep();
        deadlineWait(deadline);
        worldUpdate(true);
        if (sceneEntryPending_ || restartRequest_ || quitRequest_) {
            continue;
        }
        walkParty(input_.walkingDirection());
        compose();
        present();
        const std::uint32_t pressed = takePresses();
        if (pressed & KeyMenu) {
            mainMenu();
        } else if (pressed & KeySearch) {
            search();
        }
    }
}

resource::Scene &Game::sceneRecord(int scene) {
    if (scene < 1 || scene > resource::kSceneCount + 1) {
        static resource::Scene empty;
        empty = {};
        return empty;
    }
    return state_.tables.scenes[static_cast<std::size_t>(scene - 1)];
}

ObjectRange Game::sceneObjects() {
    const int count = static_cast<int>(state_.tables.events.size());
    const int first = sceneRecord(state_.scene).eventObjectIndex;
    const int last = std::min<int>(sceneRecord(state_.scene + 1).eventObjectIndex, count);
    return {first, last};
}

bool Game::validObject(int number) const {
    return number >= 1 && number <= static_cast<int>(state_.tables.events.size());
}

resource::EventObject &Game::object(int number) {
    if (!validObject(number)) {
        scratch_ = {};
        return scratch_;
    }
    return state_.tables.events[static_cast<std::size_t>(number - 1)];
}

const resource::Sprite *Game::objectSprite(int number) {
    const int index = number - sceneObjects().first - 1;
    if (index < 0 || index >= static_cast<int>(sceneSprites_.size())) {
        return nullptr;
    }
    const resource::Sprite &sprite = sceneSprites_[static_cast<std::size_t>(index)];
    return sprite.empty() ? nullptr : &sprite;
}

void Game::resourceStep() {
    if (sceneReloadPending_) {
        loadScene();
    }
    if (partySpriteReloadPending_) {
        partySpriteReloadPending_ = false;
        loadPartySprites();
    }
}

void Game::loadScene() {
    sceneReloadPending_ = false;
    if (sceneEntryPending_) {
        state_.waveStrength = 0;
        state_.waveDrift = 0;
    }
    map_ = resource::TileMap::load(data_, sceneRecord(state_.scene).mapNum);
    sceneSprites_.clear();
    const ObjectRange range = sceneObjects();
    for (int n = range.first + 1; n <= range.last; ++n) {
        resource::EventObject &e = object(n);
        std::optional<resource::Bytes> bytes;
        if (e.spriteNum != 0) {
            bytes = data_.decompressed(data_.mgo(), e.spriteNum);
        }
        if (bytes) {
            resource::Sprite sprite(std::move(*bytes));
            e.spriteFramesAuto = static_cast<std::uint16_t>(std::max(0, sprite.frameCount() - 1));
            sceneSprites_.push_back(std::move(sprite));
        } else {
            sceneSprites_.emplace_back();
        }
    }
    state_.anchorX = 160;
    state_.anchorY = 112;
}

void Game::loadPartySprites() {
    for (auto &sprite : partySprites_) {
        sprite = {};
    }
    auto load = [&](int chunk) -> resource::Sprite {
        if (auto bytes = data_.decompressed(data_.mgo(), chunk)) {
            return resource::Sprite(std::move(*bytes));
        }
        return {};
    };
    for (int i = 0; i <= state_.lastMember && i < kPartySlots; ++i) {
        const int role = std::clamp(state_.slots[static_cast<std::size_t>(i)].role, 0, resource::kPlayerRoleCount - 1);
        partySprites_[static_cast<std::size_t>(i)] = load(state_.tables.roles.at(resource::RoleField::SceneSprite, role));
    }
    for (int i = 1; i <= state_.followers; ++i) {
        const int slot = state_.lastMember + i;
        if (slot >= kPartySlots || slot < 0) {
            break;
        }
        partySprites_[static_cast<std::size_t>(slot)] = load(state_.slots[static_cast<std::size_t>(slot)].role);
    }
}

void Game::worldUpdate(bool triggers) {
    auto interrupted = [&] { return sceneEntryPending_ || restartRequest_ || quitRequest_; };
    if (triggers && sceneEntryPending_) {
        sceneEntryPending_ = false;
        const int scene = state_.scene;
        const std::uint16_t resume = runTrigger(sceneRecord(scene).scriptOnEnter, 0xffff);
        sceneRecord(scene).scriptOnEnter = resume;
        if (interrupted()) {
            return;
        }
        clearPresses();
        compose();
    }
    if (triggers) {
        for (int n = sceneObjects().first + 1; n <= sceneObjects().last; ++n) {
            resource::EventObject &e = object(n);
            if (e.vanishTime != 0) {
                e.vanishTime += e.vanishTime < 0 ? 1 : -1;
                continue;
            }
            if (e.state < 0) {
                if (e.x < state_.cameraX || e.x > state_.cameraX + 320 || e.y < state_.cameraY ||
                    e.y > state_.cameraY + 320) {
                    e.state = -e.state;
                    e.currentFrame = 0;
                }
                continue;
            }
            if (e.state > 0 && e.triggerMode >= 4) {
                const int dx = partyX() - e.x;
                const int dy = partyY() - e.y;
                if (std::abs(dx) + 2 * std::abs(dy) < (e.triggerMode - 4) * 32 + 16) {
                    if (e.spriteFrames != 0) {
                        e.currentFrame = 0;
                        if (dx > 0) {
                            e.direction = dy > 0 ? 3 : 2;
                        } else {
                            e.direction = dy > 0 ? 0 : 1;
                        }
                        standingPose();
                        compose();
                        present();
                    }
                    const std::uint16_t resume = runTrigger(object(n).triggerScript, static_cast<std::uint16_t>(n));
                    object(n).triggerScript = resume;
                    clearPresses();
                    if (interrupted()) {
                        return;
                    }
                }
            }
        }
    }
    for (int n = sceneObjects().first + 1; n <= sceneObjects().last; ++n) {
        resource::EventObject &e = object(n);
        if (e.state > 0 && e.vanishTime == 0 && e.autoScript != 0) {
            const std::uint16_t resume = runAuto(e.autoScript, static_cast<std::uint16_t>(n));
            object(n).autoScript = resume;
            if (interrupted()) {
                return;
            }
        }
        const resource::EventObject &o = object(n);
        if (triggers && o.state >= 2 && o.spriteNum != 0 &&
            std::abs(o.x - partyX()) + 2 * std::abs(o.y - partyY()) <= 12) {
            int direction = (o.direction + 1) % 4;
            for (int attempt = 0; attempt < 4; ++attempt, direction = (direction + 1) % 4) {
                const int cx = partyX() + ((direction == 0 || direction == 1) ? -16 : 16);
                const int cy = partyY() + ((direction == 1 || direction == 2) ? -8 : 8);
                if (!blocked(cx, cy, true, 0, true)) {
                    state_.cameraX = cx - state_.anchorX;
                    state_.cameraY = cy - state_.anchorY;
                    break;
                }
            }
        }
    }
    if (state_.chaseTimer > 0 && --state_.chaseTimer == 0) {
        state_.chaseMultiplier = 1;
    }
    ++state_.frameCounter;
}

void Game::search() {
    const int d = state_.facing;
    const int sx = (d == 2 || d == 3) ? 16 : -16;
    const int sy = (d == 3 || d == 0) ? 8 : -8;
    int points[13][2];
    points[0][0] = partyX();
    points[0][1] = partyY();
    int x = partyX();
    int y = partyY();
    for (int k = 0; k < 4; ++k) {
        points[3 * k + 1][0] = x + sx;
        points[3 * k + 1][1] = y + sy;
        points[3 * k + 2][0] = x;
        points[3 * k + 2][1] = y + 2 * sy;
        points[3 * k + 3][0] = x + 2 * sx;
        points[3 * k + 3][1] = y;
        x += sx;
        y += sy;
    }
    for (int i = 0; i < 13; ++i) {
        const int px = points[i][0];
        const int py = points[i][1];
        const int half = px % 32 != 0 ? 1 : 0;
        for (int n = sceneObjects().first + 1; n <= sceneObjects().last; ++n) {
            resource::EventObject &e = object(n);
            const int objectHalf = e.x % 32 != 0 ? 1 : 0;
            if (e.state <= 0 || e.triggerMode >= 4 || i >= e.triggerMode * 6 - 4 || e.x / 32 != px / 32 ||
                e.y / 16 != py / 16 || objectHalf != half) {
                continue;
            }
            if (e.spriteFrames * 4 > e.currentFrame) {
                e.currentFrame = 0;
                e.direction = static_cast<std::uint16_t>((state_.facing + 2) % 4);
                for (int m = 0; m <= state_.lastMember && m < kPartySlots; ++m) {
                    state_.slots[static_cast<std::size_t>(m)].frame = state_.facing * 3;
                }
                compose();
                present();
            }
            const std::uint16_t resume = runTrigger(object(n).triggerScript, static_cast<std::uint16_t>(n));
            object(n).triggerScript = resume;
            sleepMs(50);
            clearPresses();
            return;
        }
    }
}

}
