#include "game.hpp"

#include <fstream>
#include <iterator>

namespace swiftpal::engine {

namespace {

constexpr std::int32_t kMagic = 0x4C505753;
constexpr std::int32_t kVersion = 1;

template <typename Visit>
void visitSaved(SavedState &s, Visit &&visit) {
    for (int *field : {&s.scene, &s.scenePalette}) {
        visit(*field);
    }
    visit(s.night);
    for (int *field : {&s.cameraX, &s.cameraY, &s.anchorX, &s.anchorY, &s.elevation, &s.lastMember, &s.followers,
                       &s.facing, &s.chaseMultiplier, &s.chaseTimer, &s.waveStrength, &s.waveDrift}) {
        visit(*field);
    }
    visit(s.money);
    visit(s.sceneMusic);
    visit(s.frameCounter);
    visit(s.movieNumber);
    visit(s.lastTriggerObject);
    for (PartySlot &slot : s.slots) {
        for (int *field : {&slot.role, &slot.x, &slot.y, &slot.frame}) {
            visit(*field);
        }
    }
    for (Footstep &step : s.footsteps) {
        for (int *field : {&step.x, &step.y, &step.facing}) {
            visit(*field);
        }
    }
    for (InventorySlot &slot : s.inventory) {
        visit(slot.item);
        visit(slot.count);
    }
    for (resource::EventObject &e : s.tables.events) {
        visit(e.vanishTime);
        visit(e.x);
        visit(e.y);
        visit(e.layer);
        visit(e.triggerScript);
        visit(e.autoScript);
        visit(e.state);
        for (std::uint16_t *field : {&e.triggerMode, &e.spriteNum, &e.spriteFrames, &e.direction, &e.currentFrame,
                                     &e.triggerIdleFrames, &e.spriteOffset, &e.spriteFramesAuto, &e.autoIdleFrames}) {
            visit(*field);
        }
    }
    for (resource::Scene &scene : s.tables.scenes) {
        for (std::uint16_t *field : {&scene.mapNum, &scene.scriptOnEnter, &scene.scriptOnTeleport,
                                     &scene.eventObjectIndex}) {
            visit(*field);
        }
    }
    for (resource::GameObject &object : s.tables.objects) {
        for (std::uint16_t &word : object.data) {
            visit(word);
        }
    }
    for (std::uint16_t &word : s.tables.roles.words) {
        visit(word);
    }
}

class Writer {
public:
    void put(std::int32_t value) {
        const auto bits = static_cast<std::uint32_t>(value);
        for (int i = 0; i < 4; ++i) {
            bytes.push_back(static_cast<char>((bits >> (8 * i)) & 0xff));
        }
    }

    void operator()(int &value) { put(value); }
    void operator()(std::uint16_t &value) { put(value); }
    void operator()(std::uint32_t &value) { put(static_cast<std::int32_t>(value)); }
    void operator()(bool &value) { put(value ? 1 : 0); }

    std::vector<char> bytes;
};

class Reader {
public:
    explicit Reader(const std::vector<char> &bytes) : bytes_(bytes) {}

    std::int32_t next() {
        if (position_ + 4 > bytes_.size()) {
            position_ = bytes_.size();
            bad = true;
            return 0;
        }
        std::uint32_t bits = 0;
        for (int i = 0; i < 4; ++i) {
            bits |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[position_ + i])) << (8 * i);
        }
        position_ += 4;
        return static_cast<std::int32_t>(bits);
    }

    bool atEnd() const { return position_ == bytes_.size(); }

    void operator()(int &value) { value = next(); }
    void operator()(std::uint16_t &value) { value = static_cast<std::uint16_t>(next()); }
    void operator()(std::uint32_t &value) { value = static_cast<std::uint32_t>(next()); }
    void operator()(bool &value) { value = next() != 0; }

    bool bad = false;

private:
    const std::vector<char> &bytes_;
    std::size_t position_ = 0;
};

}

void Game::newGame() {
    state_.tables = data_.defaultGame();
    state_.inventory = {};
    state_.slots = {};
    state_.footsteps = {};
    state_.money = 0;
    state_.scenePalette = 0;
    state_.scene = 1;
    state_.night = false;
    state_.lastMember = 0;
    state_.cameraX = 0;
    state_.cameraY = 0;
    state_.anchorX = 160;
    state_.anchorY = 112;
    state_.elevation = 0;
    state_.followers = 0;
    state_.chaseMultiplier = 1;
    state_.chaseTimer = 0;
    state_.waveStrength = 0;
    state_.waveDrift = 0;
    state_.frameCounter = 0;
    sceneEntryPending_ = true;
    fadeInPending_ = true;
    sceneReloadPending_ = true;
    partySpriteReloadPending_ = true;
    restartRequest_ = false;
    quitRequest_ = false;
    resetDialog();
    state_.sceneMusic = 0;
    requestMusic(0, false);
    canvas_.fill(0);
    displayPalette_ = {};
}

std::filesystem::path Game::slotPath(int slot) const {
    return saveDirectory_ / (std::to_string(slot) + ".sav");
}

bool Game::slotExists(int slot) const {
    std::error_code ec;
    return std::filesystem::exists(slotPath(slot), ec);
}

bool Game::saveGame(int slot) {
    Writer writer;
    writer.put(kMagic);
    writer.put(kVersion);
    writer.put(static_cast<std::int32_t>(state_.tables.events.size()));
    visitSaved(state_, writer);
    std::error_code ec;
    std::filesystem::create_directories(saveDirectory_, ec);
    const std::filesystem::path target = slotPath(slot);
    std::filesystem::path temporary = target;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) {
            return false;
        }
        file.write(writer.bytes.data(), static_cast<std::streamsize>(writer.bytes.size()));
        if (!file) {
            return false;
        }
    }
    std::filesystem::rename(temporary, target, ec);
    return !ec;
}

bool Game::loadGame(int slot) {
    std::ifstream file(slotPath(slot), std::ios::binary);
    if (!file) {
        return false;
    }
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    Reader reader(bytes);
    const std::int32_t magic = reader.next();
    const std::int32_t version = reader.next();
    const std::int32_t count = reader.next();
    if (magic != kMagic || version != kVersion ||
        count != static_cast<std::int32_t>(data_.defaultGame().events.size())) {
        return false;
    }
    const bool music = musicOption_;
    const bool sound = soundOption_;
    fadeOut(1);
    newGame();
    musicOption_ = music;
    soundOption_ = sound;
    visitSaved(state_, reader);
    if (reader.bad || !reader.atEnd()) {
        newGame();
        return false;
    }
    sceneEntryPending_ = false;
    fadeInPending_ = true;
    sceneReloadPending_ = true;
    partySpriteReloadPending_ = true;
    requestMusic(state_.sceneMusic, true);
    return true;
}

}
