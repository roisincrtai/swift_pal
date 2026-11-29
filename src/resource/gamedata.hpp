#pragma once

#include "bitmap.hpp"
#include "mkf.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace swiftpal::resource {

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

using Palette = std::array<Color, 256>;

struct EventObject {
    int vanishTime = 0;
    int x = 0;
    int y = 0;
    int layer = 0;
    std::uint16_t triggerScript = 0;
    std::uint16_t autoScript = 0;
    int state = 0;
    std::uint16_t triggerMode = 0;
    std::uint16_t spriteNum = 0;
    std::uint16_t spriteFrames = 0;
    std::uint16_t direction = 0;
    std::uint16_t currentFrame = 0;
    std::uint16_t triggerIdleFrames = 0;
    std::uint16_t spriteOffset = 0;
    std::uint16_t spriteFramesAuto = 0;
    std::uint16_t autoIdleFrames = 0;
};

struct Scene {
    std::uint16_t mapNum = 0;
    std::uint16_t scriptOnEnter = 0;
    std::uint16_t scriptOnTeleport = 0;
    std::uint16_t eventObjectIndex = 0;
};

struct Instruction {
    std::uint16_t op = 0;
    std::array<std::uint16_t, 3> arg{};
};

constexpr int kPlayerRoleCount = 6;
constexpr int kPlayerRoleFields = 75;
constexpr int kSceneCount = 300;
constexpr int kObjectCount = 600;
constexpr int kObjectWords = 7;

enum class RoleField : int {
    Avatar = 0,
    BattleSprite = 1,
    SceneSprite = 2,
    Name = 3,
    Level = 6,
    MaxHp = 7,
    MaxMp = 8,
    Hp = 9,
    Mp = 10,
    Equipment = 11,
    AttackStrength = 17,
    MagicStrength = 18,
    Defense = 19,
    Dexterity = 20,
    FleeRate = 21,
    Magic = 32,
    WalkFrames = 64,
};

struct PlayerRoles {
    std::array<std::uint16_t, kPlayerRoleFields * kPlayerRoleCount> words{};

    std::uint16_t &at(int field, int role) { return words[static_cast<std::size_t>(field * kPlayerRoleCount + role)]; }
    std::uint16_t at(int field, int role) const { return words[static_cast<std::size_t>(field * kPlayerRoleCount + role)]; }
    std::uint16_t &at(RoleField field, int role) { return at(static_cast<int>(field), role); }
    std::uint16_t at(RoleField field, int role) const { return at(static_cast<int>(field), role); }
};

struct GameObject {
    std::array<std::uint16_t, kObjectWords> data{};
};

struct DefaultGame {
    std::vector<EventObject> events;
    std::array<Scene, kSceneCount + 1> scenes{};
    std::array<GameObject, kObjectCount> objects{};
    PlayerRoles roles;
};

class GameData {
public:
    static std::optional<GameData> load(const std::filesystem::path &directory, std::string &error);

    const std::filesystem::path &directory() const noexcept { return directory_; }

    DefaultGame defaultGame() const;
    const std::vector<Instruction> &script() const noexcept { return script_; }

    std::optional<Palette> palette(int index, bool night) const;
    std::optional<Bytes> decompressed(const MkfArchive &archive, int chunk) const;

    const MkfArchive &fbp() const noexcept { return fbp_; }
    const MkfArchive &mgo() const noexcept { return mgo_; }
    const MkfArchive &map() const noexcept { return map_; }
    const MkfArchive &gop() const noexcept { return gop_; }
    const MkfArchive &rgm() const noexcept { return rgm_; }
    const MkfArchive &data() const noexcept { return data_; }
    const MkfArchive &rng() const noexcept { return rng_; }
    const MkfArchive &sounds() const noexcept { return sounds_; }
    const MkfArchive &ball() const noexcept { return ball_; }
    std::optional<std::filesystem::path> file(const std::string &name) const;

    std::size_t messageCount() const noexcept { return messageBytes_.size(); }
    ByteView messageBytes(std::size_t index) const noexcept;
    std::size_t wordCount() const noexcept { return wordBytes_.size(); }
    ByteView wordBytes(std::size_t index) const noexcept;

private:
    GameData() = default;

    std::filesystem::path directory_;
    MkfArchive fbp_;
    MkfArchive mgo_;
    MkfArchive map_;
    MkfArchive gop_;
    MkfArchive rgm_;
    MkfArchive data_;
    MkfArchive sss_;
    MkfArchive pat_;
    MkfArchive rng_;
    MkfArchive sounds_;
    MkfArchive ball_;
    std::vector<Instruction> script_;
    std::vector<Bytes> messageBytes_;
    std::vector<Bytes> wordBytes_;
};

class TileMap {
public:
    static constexpr int kWidth = 64;
    static constexpr int kHeight = 128;

    static std::optional<TileMap> load(const GameData &data, int mapNum);

    RleBitmap tile(int x, int y, int half, int layer) const noexcept;
    bool blocked(int x, int y, int half) const noexcept;
    int height(int x, int y, int half, int layer) const noexcept;

private:
    std::uint32_t cell(int x, int y, int half) const noexcept;

    std::vector<std::uint32_t> cells_;
    Sprite tiles_;
};

}
