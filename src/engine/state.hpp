#pragma once

#include "gamedata.hpp"

#include <array>
#include <cstdint>

namespace swiftpal::engine {

struct PartySlot {
    int role = 0;
    int x = 0;
    int y = 0;
    int frame = 0;
};

struct Footstep {
    int x = 0;
    int y = 0;
    int facing = 0;
};

struct InventorySlot {
    std::uint16_t item = 0;
    int count = 0;
};

constexpr int kPartySlots = 5;
constexpr int kInventorySlots = 256;

struct SavedState {
    resource::DefaultGame tables;
    int scene = 1;
    int scenePalette = 0;
    bool night = false;
    int cameraX = 0;
    int cameraY = 0;
    int anchorX = 160;
    int anchorY = 112;
    int elevation = 0;
    int lastMember = 0;
    int followers = 0;
    int facing = 0;
    int chaseMultiplier = 1;
    int chaseTimer = 0;
    int waveStrength = 0;
    int waveDrift = 0;
    std::uint32_t money = 0;
    int sceneMusic = 0;
    std::uint32_t frameCounter = 0;
    int movieNumber = 0;
    int lastTriggerObject = 0;
    std::array<PartySlot, kPartySlots> slots{};
    std::array<Footstep, kPartySlots> footsteps{};
    std::array<InventorySlot, kInventorySlots> inventory{};
};

enum class Placement { Top, Middle, Bottom, MiddleBox };

struct DialogState {
    Placement placement = Placement::Top;
    int color = 0x4f;
    int line = 0;
    int titleX = 12;
    int titleY = 8;
    int textX = 44;
    int textY = 26;
    int icon = 0;
    int iconX = 0;
    int iconY = 0;
    int characterDelay = 3;
    bool skip = false;
    bool movie = false;
};

}
