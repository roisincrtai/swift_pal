#include "game.hpp"

#include "engine.hpp"

#include <algorithm>
#include <cstdlib>

namespace swiftpal::engine {

namespace {

using resource::RoleField;

int s16(std::uint16_t value) {
    return static_cast<std::int16_t>(value);
}

bool validRole(int role) {
    return role >= 0 && role < resource::kPlayerRoleCount;
}

}

std::uint16_t Game::runTrigger(std::uint16_t start, std::uint16_t objectNumber) {
    if (objectNumber == 0xffff) {
        objectNumber = static_cast<std::uint16_t>(state_.lastTriggerObject);
    }
    state_.lastTriggerObject = objectNumber;
    successFlag_ = true;
    dialog_.characterDelay = 3;
    std::uint16_t resume = start;
    const int current = objectNumber;
    const auto &script = data_.script();
    std::uint16_t address = start;
    bool running = true;
    while (running && address != 0 && address < script.size()) {
        checkStop();
        const resource::Instruction &in = script[address];
        const auto &arg = in.arg;
        const auto next = static_cast<std::uint16_t>(address + 1);
        switch (in.op) {
        case 0x0000:
            running = false;
            break;
        case 0x0001:
            resume = next;
            running = false;
            break;
        case 0x0002: {
            resource::EventObject &e = object(current);
            if (arg[1] == 0 || ++e.triggerIdleFrames < arg[1]) {
                resume = arg[0];
                running = false;
            } else {
                e.triggerIdleFrames = 0;
                address = next;
            }
            break;
        }
        case 0x0003: {
            resource::EventObject &e = object(current);
            if (arg[1] == 0 || ++e.triggerIdleFrames < arg[1]) {
                address = arg[0];
            } else {
                e.triggerIdleFrames = 0;
                address = next;
            }
            break;
        }
        case 0x0004:
            runTrigger(arg[0], arg[1] == 0 ? static_cast<std::uint16_t>(current) : arg[1]);
            address = next;
            break;
        case 0x0005:
            clearDialog(true);
            if (arg[2] != 0) {
                standingPose();
            }
            compose();
            present();
            sleepMs((arg[1] == 0 ? 1 : arg[1]) * 60);
            address = next;
            break;
        case 0x0006:
            address = random(1, 100) >= arg[0] ? arg[1] : next;
            break;
        case 0x0007:
            address = next;
            break;
        case 0x0008:
            resume = next;
            address = next;
            break;
        case 0x0009: {
            clearDialog(true);
            const int frames = arg[0] == 0 ? 1 : arg[0];
            Nanos deadline = now() + 100'000'000;
            for (int i = 0; i < frames; ++i) {
                deadlineWait(deadline);
                if (arg[2] != 0) {
                    standingPose();
                }
                worldUpdate(arg[1] != 0);
                compose();
                present();
            }
            address = next;
            break;
        }
        case 0x000A:
            clearDialog(false);
            address = confirmYesNo() ? next : arg[0];
            break;
        case 0x003B:
            clearDialog(true);
            beginDialog(Placement::Middle, arg[0] & 0xff, 0, arg[2]);
            address = next;
            break;
        case 0x003C:
            clearDialog(true);
            beginDialog(Placement::Top, arg[1] & 0xff, arg[0], arg[2]);
            address = next;
            break;
        case 0x003D:
            clearDialog(true);
            beginDialog(Placement::Bottom, arg[1] & 0xff, arg[0], arg[2]);
            address = next;
            break;
        case 0x003E:
            clearDialog(true);
            beginDialog(Placement::MiddleBox, arg[0] & 0xff, 0, 0);
            address = next;
            break;
        case 0x008E:
            clearDialog(true);
            canvas_ = savedScreen_;
            present();
            address = next;
            break;
        case 0xffff:
            showMessage(arg[0]);
            address = next;
            break;
        default: {
            clearDialog(true);
            const Step step = interpret(in, address, current);
            if (step.kind == Step::Next) {
                address = next;
            } else if (step.kind == Step::Jump) {
                address = step.address;
            }
            break;
        }
        }
        if (restartRequest_ || quitRequest_) {
            break;
        }
    }
    endDialog();
    return resume;
}

std::uint16_t Game::runAuto(std::uint16_t start, std::uint16_t objectNumber) {
    const int current = objectNumber;
    const auto &script = data_.script();
    std::uint16_t address = start;
    for (int dispatched = 0;; ++dispatched) {
        if (address >= script.size() || dispatched == 64) {
            return address;
        }
        const resource::Instruction &in = script[address];
        const auto &arg = in.arg;
        const auto next = static_cast<std::uint16_t>(address + 1);
        switch (in.op) {
        case 0x0000:
            return address;
        case 0x0001:
            return next;
        case 0x0002: {
            resource::EventObject &e = object(current);
            if (arg[1] == 0 || ++e.autoIdleFrames < arg[1]) {
                return arg[0];
            }
            e.autoIdleFrames = 0;
            return next;
        }
        case 0x0003: {
            resource::EventObject &e = object(current);
            if (arg[1] == 0 || ++e.autoIdleFrames < arg[1]) {
                address = arg[0];
                continue;
            }
            e.autoIdleFrames = 0;
            return next;
        }
        case 0x0004:
            runTrigger(arg[0], arg[1] == 0 ? static_cast<std::uint16_t>(current) : arg[1]);
            return next;
        case 0x0006:
            if (random(1, 100) >= arg[0]) {
                if (arg[1] != 0) {
                    address = arg[1];
                    continue;
                }
                return address;
            }
            return next;
        case 0x0009: {
            resource::EventObject &e = object(current);
            if (++e.autoIdleFrames >= arg[0]) {
                e.autoIdleFrames = 0;
                return next;
            }
            return address;
        }
        case 0xffff:
        case 0x00a7:
            return next;
        default: {
            const Step step = interpret(in, address, current);
            return step.kind == Step::Next ? next : step.address;
        }
        }
    }
}

Game::Step Game::interpret(const resource::Instruction &in, std::uint16_t address, int current) {
    const auto &arg = in.arg;
    const int target = (arg[0] != 0 && arg[0] != 0xffff) ? arg[0] : current;
    auto &roles = state_.tables.roles;
    auto jump = [](std::uint16_t to) { return Step{Step::Jump, to}; };
    auto fail = [&](std::uint16_t to) {
        successFlag_ = false;
        return Step{Step::Jump, to};
    };
    const Step retry{Step::Retry, address};
    const Step advance{};
    auto roleOf = [&](std::uint16_t operand) { return operand == 0 ? current : operand - 1; };
    auto inSceneRange = [&](int number) {
        const ObjectRange range = sceneObjects();
        return number > range.first && number <= range.last;
    };
    const int aheadX = partyX() + ((state_.facing == 0 || state_.facing == 1) ? -16 : 16);
    const int aheadY = partyY() + ((state_.facing == 1 || state_.facing == 2) ? -8 : 8);

    switch (in.op) {
    case 0x000b:
    case 0x000c:
    case 0x000d:
    case 0x000e:
        object(current).direction = static_cast<std::uint16_t>(in.op - 0x000b);
        objectStep(current, 2);
        return advance;
    case 0x000f: {
        resource::EventObject &c = object(current);
        if (arg[0] != 0xffff) {
            c.direction = arg[0];
        }
        if (arg[1] != 0xffff) {
            c.currentFrame = arg[1];
        }
        return advance;
    }
    case 0x0010:
        return objectWalkTo(current, arg[0], arg[1], arg[2], 3) ? advance : retry;
    case 0x0011:
    case 0x007c:
        if ((current & 1) != static_cast<int>(state_.frameCounter & 1) &&
            objectWalkTo(current, arg[0], arg[1], arg[2], in.op == 0x0011 ? 2 : 4)) {
            return advance;
        }
        return retry;
    case 0x0012: {
        resource::EventObject &t = object(target);
        t.x = s16(arg[1]) + partyX();
        t.y = s16(arg[2]) + partyY();
        return advance;
    }
    case 0x0013: {
        resource::EventObject &t = object(target);
        t.x = arg[1];
        t.y = arg[2];
        return advance;
    }
    case 0x0014: {
        resource::EventObject &c = object(current);
        c.currentFrame = arg[0];
        c.direction = 0;
        return advance;
    }
    case 0x0015:
        state_.facing = arg[0];
        if (arg[2] < kPartySlots) {
            state_.slots[arg[2]].frame = arg[0] * 3 + arg[1];
        }
        return advance;
    case 0x0016:
        if (arg[0] != 0) {
            resource::EventObject &t = object(target);
            t.direction = arg[1];
            t.currentFrame = arg[2];
        }
        return advance;
    case 0x0019:
    case 0x001a: {
        const int role = roleOf(arg[2]);
        if (validRole(role) && arg[0] < resource::kPlayerRoleFields) {
            std::uint16_t &field = roles.at(static_cast<int>(arg[0]), role);
            field = static_cast<std::uint16_t>(in.op == 0x0019 ? field + s16(arg[1]) : arg[1]);
        }
        return advance;
    }
    case 0x001b:
    case 0x001c:
    case 0x001d: {
        const int amount = s16(arg[1]);
        const int deltaHp = in.op == 0x001c ? 0 : amount;
        const int deltaMp = in.op == 0x001b ? 0 : amount;
        bool changed = false;
        if (arg[0] != 0) {
            for (int m = 0; m <= state_.lastMember && m < kPartySlots; ++m) {
                changed = adjustHpMp(state_.slots[static_cast<std::size_t>(m)].role, deltaHp, deltaMp) || changed;
            }
        } else {
            changed = adjustHpMp(current, deltaHp, deltaMp);
        }
        if (!changed) {
            successFlag_ = false;
        }
        return advance;
    }
    case 0x001e: {
        const int amount = s16(arg[0]);
        if (amount < 0 && state_.money < static_cast<std::uint32_t>(-amount)) {
            return jump(arg[1]);
        }
        state_.money += static_cast<std::uint32_t>(amount);
        return advance;
    }
    case 0x001f:
        addItem(arg[0], s16(arg[1]) == 0 ? 1 : s16(arg[1]));
        return advance;
    case 0x0020: {
        const int count = arg[1] == 0 ? 1 : arg[1];
        if (count <= itemCount(arg[0]) || arg[2] == 0) {
            addItem(arg[0], -count);
            return advance;
        }
        return jump(arg[2]);
    }
    case 0x0022:
        if (arg[0] != 0) {
            successFlag_ = false;
            for (int m = 0; m <= state_.lastMember && m < kPartySlots; ++m) {
                if (revive(state_.slots[static_cast<std::size_t>(m)].role, arg[1])) {
                    successFlag_ = true;
                }
            }
        } else if (!revive(current, arg[1])) {
            successFlag_ = false;
        }
        return advance;
    case 0x0024:
        if (arg[0] != 0) {
            object(target).autoScript = arg[1];
        }
        return advance;
    case 0x0025:
        if (arg[0] != 0) {
            object(target).triggerScript = arg[1];
        }
        return advance;
    case 0x0035:
        shakeFrames_ = arg[0];
        shakeAmplitude_ = arg[1] == 0 ? 4 : arg[1];
        return advance;
    case 0x0036:
        state_.movieNumber = arg[0];
        return advance;
    case 0x0038: {
        const std::uint16_t teleport = sceneRecord(state_.scene).scriptOnTeleport;
        if (teleport == 0) {
            return fail(arg[0]);
        }
        runTrigger(teleport, 0xffff);
        return advance;
    }
    case 0x003f:
    case 0x0044:
    case 0x0097:
        partyRide(current, arg[0], arg[1], arg[2], in.op == 0x003f ? 2 : in.op == 0x0044 ? 4 : 8);
        return advance;
    case 0x0040:
        if (arg[0] != 0) {
            object(target).triggerMode = arg[1];
        }
        return advance;
    case 0x0041:
        successFlag_ = false;
        return advance;
    case 0x0043:
        state_.sceneMusic = arg[0];
        requestMusic(arg[0], arg[1] != 1);
        return advance;
    case 0x0046:
        placeParty(arg[0], arg[1], arg[2]);
        return advance;
    case 0x0047:
        playSound(arg[0]);
        return advance;
    case 0x0049:
        if (arg[0] != 0) {
            object(target).state = s16(arg[1]);
        }
        return advance;
    case 0x004b:
        object(current).vanishTime = -15;
        return advance;
    case 0x004c:
        chase(current, arg[1] == 0 ? 4 : arg[1], arg[0] == 0 ? 8 : arg[0], arg[2] != 0);
        return advance;
    case 0x004d:
        clearPresses();
        do {
            sleepMs(5);
        } while ((peekPresses() & (KeySearch | KeyMenu)) == 0);
        clearPresses();
        return advance;
    case 0x004e:
        fadeOut(1);
        restartRequest_ = true;
        return jump(0);
    case 0x004f:
        fadeColor(2, 0x1a, false);
        return advance;
    case 0x0050:
        present();
        fadeOut(arg[0] == 0 ? 1 : arg[0]);
        fadeInPending_ = true;
        return advance;
    case 0x0051:
        present();
        fadeIn(state_.scenePalette, state_.night, s16(arg[0]) > 0 ? arg[0] : 1);
        fadeInPending_ = false;
        return advance;
    case 0x0052: {
        resource::EventObject &c = object(current);
        c.state = -c.state;
        c.vanishTime = arg[0] == 0 ? 800 : arg[0];
        return advance;
    }
    case 0x0053:
    case 0x0054:
        state_.night = in.op == 0x0054;
        return advance;
    case 0x0058:
        if (itemCount(arg[0]) < s16(arg[1])) {
            return jump(arg[2]);
        }
        return advance;
    case 0x0059:
        if (arg[0] >= 1 && arg[0] <= resource::kSceneCount && arg[0] != state_.scene) {
            state_.scene = arg[0];
            sceneReloadPending_ = true;
            sceneEntryPending_ = true;
            state_.elevation = 0;
        }
        return advance;
    case 0x005a:
        if (current >= 0 && current < 6) {
            roles.at(RoleField::Hp, current) = static_cast<std::uint16_t>(roles.at(RoleField::Hp, current) / 2);
        }
        return advance;
    case 0x005f:
        if (current >= 0 && current < 6) {
            roles.at(RoleField::Hp, current) = 0;
        }
        return advance;
    case 0x0062:
    case 0x0063:
        state_.chaseTimer = arg[0];
        state_.chaseMultiplier = in.op == 0x0062 ? 0 : 3;
        return advance;
    case 0x0065:
        if (arg[0] < 6) {
            roles.at(RoleField::SceneSprite, arg[0]) = arg[1];
            if (arg[2] != 0) {
                loadPartySprites();
            }
        }
        return advance;
    case 0x006c: {
        resource::EventObject &t = object(target);
        t.x += s16(arg[1]);
        t.y += s16(arg[2]);
        objectStep(target, 0);
        return advance;
    }
    case 0x006d:
        if (arg[0] >= 1 && arg[0] <= resource::kSceneCount) {
            resource::Scene &scene = sceneRecord(arg[0]);
            if (arg[1] != 0) {
                scene.scriptOnEnter = arg[1];
            }
            if (arg[2] != 0) {
                scene.scriptOnTeleport = arg[2];
            }
            if (arg[1] == 0 && arg[2] == 0) {
                scene.scriptOnEnter = 0;
                scene.scriptOnTeleport = 0;
            }
        }
        return advance;
    case 0x006e:
        recordFootstep();
        state_.cameraX += s16(arg[0]);
        state_.cameraY += s16(arg[1]);
        state_.elevation = arg[2] * 8;
        if (arg[0] != 0 || arg[1] != 0) {
            walkingPose();
        }
        return advance;
    case 0x006f: {
        resource::EventObject &c = object(current);
        const int state = object(target).state;
        if (state == s16(arg[1])) {
            c.state = s16(arg[1]);
        }
        return advance;
    }
    case 0x0070:
    case 0x007a:
    case 0x007b:
        partyWalkTo(arg[0], arg[1], arg[2], in.op == 0x0070 ? 2 : in.op == 0x007a ? 4 : 8);
        return advance;
    case 0x0071:
        state_.waveStrength = arg[0];
        state_.waveDrift = s16(arg[1]);
        return advance;
    case 0x0073:
    case 0x009b:
        compose();
        present();
        return advance;
    case 0x0075: {
        int count = 0;
        for (std::uint16_t value : arg) {
            if (value != 0) {
                state_.slots[static_cast<std::size_t>(count++)].role = value - 1;
            }
        }
        if (count == 0) {
            state_.slots[0].role = 0;
            count = 1;
        }
        state_.lastMember = count - 1;
        loadPartySprites();
        return advance;
    }
    case 0x0076:
        canvas_.fill(0);
        present();
        return advance;
    case 0x0077:
        requestMusic(0, false);
        state_.sceneMusic = 0;
        return advance;
    case 0x0079:
        for (int m = 0; m <= state_.lastMember && m < kPartySlots; ++m) {
            const int role = state_.slots[static_cast<std::size_t>(m)].role;
            if (validRole(role) && roles.at(RoleField::Name, role) == arg[0]) {
                return jump(arg[1]);
            }
        }
        return advance;
    case 0x007d: {
        resource::EventObject &t = object(target);
        t.x += s16(arg[1]);
        t.y += s16(arg[2]);
        return advance;
    }
    case 0x007e:
        object(target).layer = s16(arg[1]);
        return advance;
    case 0x007f: {
        const int slots = std::min(state_.lastMember + state_.followers, 4);
        auto shiftSlots = [&](int dx, int dy) {
            for (int i = 0; i <= slots; ++i) {
                state_.slots[static_cast<std::size_t>(i)].x += dx;
                state_.slots[static_cast<std::size_t>(i)].y += dy;
            }
        };
        if (arg[0] == 0 && arg[1] == 0) {
            const int dx = state_.slots[0].x - 160;
            const int dy = state_.slots[0].y - 112;
            state_.cameraX += dx;
            state_.cameraY += dy;
            state_.anchorX = 160;
            state_.anchorY = 112;
            shiftSlots(-dx, -dy);
            if (arg[2] != 0xffff) {
                compose();
                present();
            }
            return advance;
        }
        Nanos deadline = now() + 100'000'000;
        const int repeats = s16(arg[2]) >= 2 ? s16(arg[2]) : 1;
        for (int i = 0; i < repeats; ++i) {
            if (arg[2] == 0xffff) {
                const int newX = arg[0] * 32 - 160;
                const int newY = arg[1] * 16 - 112;
                shiftSlots(state_.cameraX - newX, state_.cameraY - newY);
                state_.cameraX = newX;
                state_.cameraY = newY;
            } else {
                const int dx = s16(arg[0]);
                const int dy = s16(arg[1]);
                state_.cameraX += dx;
                state_.cameraY += dy;
                state_.anchorX -= dx;
                state_.anchorY -= dy;
                shiftSlots(-dx, -dy);
                worldUpdate(false);
            }
            compose();
            present();
            deadlineWait(deadline);
        }
        return advance;
    }
    case 0x0080:
        state_.night = !state_.night;
        installPalette(state_.scenePalette, state_.night);
        return advance;
    case 0x0081: {
        if (!inSceneRange(arg[0])) {
            return fail(arg[2]);
        }
        resource::EventObject &t = object(arg[0]);
        const int dx = t.x - aheadX;
        const int dy = t.y - aheadY;
        if (std::abs(dx) + std::abs(2 * dy) < arg[1] * 32 + 16 && t.state > 0) {
            if (arg[1] > 0) {
                t.triggerMode = static_cast<std::uint16_t>(5 + arg[1]);
            }
            return advance;
        }
        return fail(arg[2]);
    }
    case 0x0082:
        return objectWalkTo(current, arg[0], arg[1], arg[2], 8) ? advance : retry;
    case 0x0083: {
        if (!inSceneRange(arg[0])) {
            return fail(arg[2]);
        }
        const resource::EventObject &c = object(current);
        const int cx = c.x;
        const int cy = c.y;
        const resource::EventObject &t = object(arg[0]);
        if (std::abs(cx - t.x) + std::abs(2 * (cy - t.y)) >= arg[1] * 32 + 16) {
            return fail(arg[2]);
        }
        return advance;
    }
    case 0x0084: {
        if (!inSceneRange(arg[0]) || blockedByMap(aheadX, aheadY)) {
            return fail(arg[2]);
        }
        resource::EventObject &t = object(arg[0]);
        t.x = aheadX;
        t.y = aheadY;
        t.state = s16(arg[1]);
        return advance;
    }
    case 0x0085:
        sleepMs(arg[0] * 80);
        return advance;
    case 0x0086: {
        const int needed = arg[1] == 0 ? 1 : arg[1];
        int count = 0;
        for (int m = 0; m <= state_.lastMember && m < kPartySlots; ++m) {
            const int role = state_.slots[static_cast<std::size_t>(m)].role;
            if (!validRole(role)) {
                continue;
            }
            for (int slot = 0; slot < 6; ++slot) {
                if (roles.at(static_cast<int>(RoleField::Equipment) + slot, role) == arg[0]) {
                    ++count;
                }
            }
        }
        if (count < needed) {
            return jump(arg[2]);
        }
        return advance;
    }
    case 0x0087:
        objectStep(target, 0);
        return advance;
    case 0x008b:
        state_.scenePalette = arg[0];
        if (!fadeInPending_) {
            installPalette(state_.scenePalette, false);
        }
        return advance;
    case 0x008c:
        fadeColor(arg[1] == 0 ? 1 : arg[1], arg[0] & 0xff, arg[2] != 0);
        fadeInPending_ = false;
        return advance;
    case 0x008f:
        state_.money /= 2;
        return advance;
    case 0x0090:
        if (arg[0] < resource::kObjectCount && arg[2] <= 4) {
            state_.tables.objects[arg[0]].data[static_cast<std::size_t>(arg[2] + 2)] = arg[1];
        }
        return advance;
    case 0x0093: {
        const int v = s16(arg[0]);
        if (v > 0) {
            compose();
            fadeIn(state_.scenePalette, state_.night, v);
        } else if (v < 0) {
            fadeOut(-v);
        }
        fadeInPending_ = v < 0;
        return advance;
    }
    case 0x0094:
        if (object(target).state == s16(arg[1])) {
            return jump(arg[2]);
        }
        return advance;
    case 0x0095:
        if (state_.scene == arg[0]) {
            return jump(arg[1]);
        }
        return advance;
    case 0x0098:
        for (int i = 0; i < 2; ++i) {
            const std::uint16_t value = arg[static_cast<std::size_t>(i)];
            if (value == 0) {
                continue;
            }
            state_.followers = i + 1;
            const int slot = state_.lastMember + i + 1;
            if (slot >= 0 && slot < kPartySlots) {
                const Footstep &step = state_.footsteps[static_cast<std::size_t>(3 + i)];
                PartySlot &party = state_.slots[static_cast<std::size_t>(slot)];
                party.role = value;
                party.x = step.x - state_.cameraX;
                party.y = step.y - state_.cameraY;
                party.frame = step.facing * 3;
            }
        }
        if (arg[0] == 0 && arg[1] == 0) {
            state_.followers = 0;
        }
        loadPartySprites();
        return advance;
    case 0x0099:
        if (arg[0] == 0xffff) {
            sceneRecord(state_.scene).mapNum = arg[1];
            sceneReloadPending_ = true;
            resourceStep();
        } else if (arg[0] >= 1 && arg[0] <= resource::kSceneCount) {
            sceneRecord(arg[0]).mapNum = arg[1];
        }
        return advance;
    case 0x009a:
        for (int i = arg[0]; i <= arg[1]; ++i) {
            object(i).state = s16(arg[2]);
        }
        return advance;
    case 0x00a0:
        quitRequest_ = true;
        restartRequest_ = true;
        return jump(0);
    case 0x00a1: {
        const int x = state_.slots[0].x;
        const int y = state_.slots[0].y;
        for (Footstep &step : state_.footsteps) {
            step = {x + state_.cameraX, y + state_.cameraY, state_.facing};
        }
        for (int m = 1; m <= state_.lastMember && m < kPartySlots; ++m) {
            state_.slots[static_cast<std::size_t>(m)].x = x;
            state_.slots[static_cast<std::size_t>(m)].y = y - 1;
        }
        standingPose();
        return advance;
    }
    case 0x00a2:
        if (arg[0] > 0) {
            const int r = random(0, arg[0] - 1);
            return jump(static_cast<std::uint16_t>(address + 1 + r));
        }
        return advance;
    case 0x00a3:
        state_.sceneMusic = arg[1];
        requestMusic(arg[1], true);
        return advance;
    case 0x00a6:
        savedScreen_ = canvas_;
        return advance;
    default:
        return advance;
    }
}

void Game::addItem(int item, int amount) {
    if (item == 0 || amount == 0) {
        return;
    }
    for (InventorySlot &slot : state_.inventory) {
        if (slot.item == item) {
            slot.count = std::max(0, slot.count + amount);
            if (slot.count == 0) {
                slot.item = 0;
            }
            return;
        }
    }
    if (amount < 0) {
        return;
    }
    for (InventorySlot &slot : state_.inventory) {
        if (slot.item == 0) {
            slot.item = static_cast<std::uint16_t>(item);
            slot.count = amount;
            return;
        }
    }
}

int Game::itemCount(int item) const {
    for (const InventorySlot &slot : state_.inventory) {
        if (slot.item == item) {
            return slot.count;
        }
    }
    return 0;
}

bool Game::adjustHpMp(int role, int deltaHp, int deltaMp) {
    if (!validRole(role)) {
        return false;
    }
    auto &roles = state_.tables.roles;
    const int hp = roles.at(RoleField::Hp, role);
    const int mp = roles.at(RoleField::Mp, role);
    if (hp == 0) {
        return false;
    }
    const int newHp = std::clamp(hp + deltaHp, 0, static_cast<int>(roles.at(RoleField::MaxHp, role)));
    const int newMp = std::clamp(mp + deltaMp, 0, static_cast<int>(roles.at(RoleField::MaxMp, role)));
    roles.at(RoleField::Hp, role) = static_cast<std::uint16_t>(newHp);
    roles.at(RoleField::Mp, role) = static_cast<std::uint16_t>(newMp);
    return newHp != hp || newMp != mp;
}

bool Game::revive(int role, int tenths) {
    if (!validRole(role)) {
        return false;
    }
    auto &roles = state_.tables.roles;
    if (roles.at(RoleField::Hp, role) != 0) {
        return false;
    }
    const std::int64_t hp = static_cast<std::int64_t>(roles.at(RoleField::MaxHp, role)) * tenths / 10;
    roles.at(RoleField::Hp, role) = static_cast<std::uint16_t>(hp);
    return true;
}

}
