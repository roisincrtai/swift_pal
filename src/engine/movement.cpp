#include "game.hpp"

#include <algorithm>
#include <cstdlib>

namespace swiftpal::engine {

namespace {

int strideX(int direction) {
    return (direction == 0 || direction == 1) ? -16 : 16;
}

int strideY(int direction) {
    return (direction == 1 || direction == 2) ? -8 : 8;
}

int heading(int dx, int dy) {
    if (dy < 0) {
        return dx < 0 ? 1 : 2;
    }
    return dx < 0 ? 0 : 3;
}

int signStep(int d, int k) {
    return d > 0 ? k : -k;
}

struct HalfCell {
    int x = 0;
    int y = 0;
    int half = 0;
};

HalfCell halfCell(int x, int y) {
    HalfCell cell{x / 32, y / 16, 0};
    const int rx = x % 32;
    const int ry = y % 16;
    if (rx + 2 * ry >= 16) {
        if (rx + 2 * ry >= 48) {
            ++cell.x;
            ++cell.y;
        } else if (32 - rx + 2 * ry < 16) {
            ++cell.x;
        } else if (32 - rx + 2 * ry < 48) {
            cell.half = 1;
        } else {
            ++cell.y;
        }
    }
    return cell;
}

}

bool Game::blocked(int x, int y, bool checkObjects, int excluded, bool rangeCheck) {
    if (!map_) {
        return true;
    }
    if (rangeCheck) {
        const int cx = x / 32;
        const int cy = y / 16;
        const int bx = state_.anchorX / 32;
        const int by = state_.anchorY / 16;
        if (cx < bx || cx >= 64 - bx - 1 || cy < by || cy >= 2048 - by - 1) {
            return true;
        }
    }
    const HalfCell cell = halfCell(x, y);
    if (map_->blocked(cell.x, cell.y, cell.half)) {
        return true;
    }
    if (checkObjects) {
        const ObjectRange range = sceneObjects();
        for (int n = range.first + 1; n <= range.last; ++n) {
            if (n == excluded) {
                continue;
            }
            const resource::EventObject &e = object(n);
            if (e.state >= 2 && std::abs(e.x - x) + 2 * std::abs(e.y - y) < 16) {
                return true;
            }
        }
    }
    return false;
}

void Game::pushFootstep(Footstep step) {
    for (int i = kPartySlots - 1; i > 0; --i) {
        state_.footsteps[static_cast<std::size_t>(i)] = state_.footsteps[static_cast<std::size_t>(i - 1)];
    }
    state_.footsteps[0] = step;
}

void Game::recordFootstep() {
    pushFootstep({partyX(), partyY(), state_.facing});
}

void Game::walkParty(int direction) {
    if (direction == kNoDirection) {
        standingPose();
        return;
    }
    state_.facing = direction;
    const int oldX = partyX();
    const int oldY = partyY();
    if (blocked(oldX + strideX(direction), oldY + strideY(direction), true, 0, true)) {
        standingPose();
        return;
    }
    pushFootstep({oldX, oldY, direction});
    state_.cameraX += strideX(direction);
    state_.cameraY += strideY(direction);
    walkingPose();
}

int Game::walkFrames(int role) const {
    return state_.tables.roles.at(resource::RoleField::WalkFrames, std::clamp(role, 0, resource::kPlayerRoleCount - 1));
}

void Game::walkingPose() {
    walkPhase_ = (walkPhase_ + 1) % 4;
    int lead = 0;
    int follow = 0;
    if (walkPhase_ & 1) {
        lead = (walkPhase_ + 1) / 2;
        follow = 3 - lead;
    }
    auto &slots = state_.slots;
    const auto &steps = state_.footsteps;
    const int d = state_.facing;
    slots[0].x = state_.anchorX;
    slots[0].y = state_.anchorY;
    slots[0].frame = walkFrames(slots[0].role) == 4 ? d * 4 + walkPhase_ : d * 3 + lead;
    for (int i = 1; i <= state_.lastMember && i < kPartySlots; ++i) {
        const Footstep &step = steps[1];
        const int baseX = step.x - state_.cameraX;
        const int baseY = step.y - state_.cameraY;
        int x = baseX;
        int y = baseY;
        if (i == 2) {
            x += (step.facing == 3 || step.facing == 1) ? -16 : 16;
            y += 8;
        } else {
            x += (step.facing == 1 || step.facing == 0) ? 16 : -16;
            y += (step.facing == 1 || step.facing == 2) ? 8 : -8;
        }
        if (blocked(x + state_.cameraX, y + state_.cameraY, true, 0, true)) {
            x = baseX;
            y = baseY;
        }
        PartySlot &slot = slots[static_cast<std::size_t>(i)];
        slot.x = x;
        slot.y = y;
        const int facing = steps[2].facing;
        slot.frame = walkFrames(slot.role) == 4 ? facing * 4 + walkPhase_ : facing * 3 + lead;
    }
    for (int i = 1; i <= state_.followers; ++i) {
        const int index = state_.lastMember + i;
        if (index >= kPartySlots || 2 + i >= kPartySlots) {
            break;
        }
        const Footstep &step = steps[static_cast<std::size_t>(2 + i)];
        PartySlot &slot = slots[static_cast<std::size_t>(index)];
        slot.x = step.x - state_.cameraX;
        slot.y = step.y - state_.cameraY;
        slot.frame = step.facing * 3 + follow;
    }
}

void Game::standingPose() {
    auto count = [&](int role) {
        const int frames = walkFrames(role);
        return frames == 0 ? 3 : frames;
    };
    auto &slots = state_.slots;
    const auto &steps = state_.footsteps;
    slots[0].frame = state_.facing * count(slots[0].role);
    for (int i = 1; i <= state_.lastMember && i < kPartySlots; ++i) {
        PartySlot &slot = slots[static_cast<std::size_t>(i)];
        slot.frame = steps[2].facing * count(slot.role);
    }
    for (int i = 1; i <= state_.followers; ++i) {
        const int index = state_.lastMember + i;
        if (index >= kPartySlots || 2 + i >= kPartySlots) {
            break;
        }
        slots[static_cast<std::size_t>(index)].frame = steps[static_cast<std::size_t>(2 + i)].facing * 3;
    }
    walkPhase_ = walkPhase_ < 2 ? 2 : 0;
}

void Game::objectStep(int number, int speed) {
    if (!validObject(number)) {
        return;
    }
    resource::EventObject &e = object(number);
    const int d = e.direction;
    e.x += (d == 1 || d == 0) ? -2 * speed : 2 * speed;
    e.y += (d == 1 || d == 2) ? -speed : speed;
    if (e.spriteFrames > 0) {
        e.currentFrame = static_cast<std::uint16_t>((e.currentFrame + 1) % (e.spriteFrames == 3 ? 4 : e.spriteFrames));
    } else if (e.spriteFramesAuto > 0) {
        e.currentFrame = static_cast<std::uint16_t>((e.currentFrame + 1) % e.spriteFramesAuto);
    }
}

bool Game::objectWalkTo(int number, int x, int y, int half, int speed) {
    resource::EventObject &e = object(number);
    const int tx = x * 32 + half * 16;
    const int ty = y * 16 + half * 8;
    const int dx = tx - e.x;
    const int dy = ty - e.y;
    e.direction = static_cast<std::uint16_t>(heading(dx, dy));
    if (std::abs(dx) < 2 * speed || std::abs(dy) < 2 * speed) {
        e.x = tx;
        e.y = ty;
    } else {
        objectStep(number, speed);
    }
    if (e.x == tx && e.y == ty) {
        e.currentFrame = 0;
        return true;
    }
    return false;
}

void Game::partyWalkTo(int x, int y, int half, int speed) {
    const int tx = x * 32 + half * 16;
    const int ty = y * 16 + half * 8;
    Nanos deadline = now();
    while (partyX() != tx || partyY() != ty) {
        deadlineWait(deadline);
        recordFootstep();
        const int dx = tx - partyX();
        const int dy = ty - partyY();
        state_.facing = heading(dx, dy);
        state_.cameraX += std::abs(dx) <= 2 * speed ? dx : signStep(dx, 2 * speed);
        state_.cameraY += std::abs(dy) <= speed ? dy : signStep(dy, speed);
        walkingPose();
        worldUpdate(false);
        compose();
        present();
    }
    standingPose();
}

void Game::partyRide(int carrier, int x, int y, int half, int speed) {
    const int tx = x * 32 + half * 16;
    const int ty = y * 16 + half * 8;
    Nanos deadline = now();
    while (partyX() != tx || partyY() != ty) {
        deadlineWait(deadline);
        const int dx = tx - partyX();
        const int dy = ty - partyY();
        state_.facing = heading(dx, dy);
        const int mx = std::abs(dx) > 2 * speed ? signStep(dx, 2 * speed) : dx;
        const int my = std::abs(dy) > speed ? signStep(dy, speed) : dy;
        pushFootstep({partyX() + mx, partyY() + my, state_.facing});
        state_.cameraX += mx;
        state_.cameraY += my;
        resource::EventObject &e = object(carrier);
        e.x += mx;
        e.y += my;
        worldUpdate(false);
        compose();
        present();
    }
}

void Game::chase(int chaser, int speed, int range, bool floating) {
    int move = 0;
    if (state_.chaseMultiplier != 0) {
        resource::EventObject &e = object(chaser);
        int dx = partyX() - e.x;
        int dy = partyY() - e.y;
        if (dx == 0) {
            dx = random(0, 1) == 1 ? -1 : 1;
        }
        if (dy == 0) {
            dy = random(0, 1) == 1 ? -1 : 1;
        }
        const HalfCell cell = halfCell(e.x, e.y);
        const int homeX = cell.x * 32 + cell.half * 16;
        const int homeY = cell.y * 16 + cell.half * 8;
        if (std::abs(dx) + 2 * std::abs(dy) < range * 32 * state_.chaseMultiplier) {
            e.direction = static_cast<std::uint16_t>(heading(dx, dy));
            if (floating) {
                move = speed;
            } else {
                const int px = e.x + (dx > 0 ? 16 : -16);
                const int py = e.y + (dy > 0 ? 8 : -8);
                if (!blocked(px, py, true, chaser, false)) {
                    move = speed;
                } else {
                    e.x = homeX;
                    e.y = homeY;
                }
                static constexpr int nudges[4][2] = {{-4, 2}, {-4, -2}, {4, -2}, {4, 2}};
                for (const auto &nudge : nudges) {
                    e.x += nudge[0];
                    e.y += nudge[1];
                    if (blockedByMap(e.x, e.y)) {
                        e.x = homeX;
                        e.y = homeY;
                    }
                }
            }
        }
    } else if (state_.frameCounter & 1) {
        resource::EventObject &e = object(chaser);
        e.direction = static_cast<std::uint16_t>((e.direction + 1) % 4);
    }
    objectStep(chaser, move);
}

void Game::placeParty(int x, int y, int half) {
    state_.cameraX = x * 32 + half * 16 - state_.anchorX;
    state_.cameraY = y * 16 + half * 8 - state_.anchorY;
    int px = state_.anchorX;
    int py = state_.anchorY;
    const int d = state_.facing;
    const int ox = (d == 1 || d == 0) ? 16 : -16;
    const int oy = (d == 1 || d == 2) ? 8 : -8;
    for (int i = 0; i < kPartySlots; ++i) {
        state_.slots[static_cast<std::size_t>(i)].x = px;
        state_.slots[static_cast<std::size_t>(i)].y = py;
        state_.footsteps[static_cast<std::size_t>(i)] = {px + state_.cameraX, py + state_.cameraY, d};
        px += ox;
        py += oy;
    }
}

}
