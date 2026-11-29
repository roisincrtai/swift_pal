#include "gamedata.hpp"

#include "yj2.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace swiftpal::resource {

namespace {

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::optional<std::filesystem::path> findFile(const std::filesystem::path &directory, const std::string &name) {
    std::error_code ec;
    const std::string wanted = lowercase(name);
    for (const auto &entry : std::filesystem::directory_iterator(directory, ec)) {
        if (lowercase(entry.path().filename().string()) == wanted) {
            return entry.path();
        }
    }
    return std::nullopt;
}

std::optional<Bytes> readFile(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    return Bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

bool openArchive(const std::filesystem::path &directory, const std::string &name, MkfArchive &out,
                 std::string &error) {
    auto path = findFile(directory, name);
    if (!path) {
        error = "missing " + name;
        return false;
    }
    auto archive = MkfArchive::load(*path);
    if (!archive) {
        error = "unreadable " + name;
        return false;
    }
    out = std::move(*archive);
    return true;
}

std::int16_t asSigned(std::uint16_t value) {
    return static_cast<std::int16_t>(value);
}

}

std::optional<GameData> GameData::load(const std::filesystem::path &directory, std::string &error) {
    GameData game;
    game.directory_ = directory;
    const std::pair<const char *, MkfArchive *> archives[] = {
        {"fbp.mkf", &game.fbp_}, {"mgo.mkf", &game.mgo_}, {"map.mkf", &game.map_}, {"gop.mkf", &game.gop_},
        {"rgm.mkf", &game.rgm_}, {"data.mkf", &game.data_}, {"sss.mkf", &game.sss_}, {"pat.mkf", &game.pat_},
        {"rng.mkf", &game.rng_}, {"sounds.mkf", &game.sounds_}, {"ball.mkf", &game.ball_},
    };
    for (const auto &[name, archive] : archives) {
        if (!openArchive(directory, name, *archive, error)) {
            return std::nullopt;
        }
    }

    const ByteView scriptBytes = game.sss_.chunk(4);
    game.script_.resize(scriptBytes.size() / 8);
    for (std::size_t i = 0; i < game.script_.size(); ++i) {
        auto &instruction = game.script_[i];
        instruction.op = readU16(scriptBytes, i * 8);
        for (std::size_t a = 0; a < 3; ++a) {
            instruction.arg[a] = readU16(scriptBytes, i * 8 + 2 + a * 2);
        }
    }

    auto wordPath = findFile(directory, "word.dat");
    auto messagePath = findFile(directory, "m.msg");
    if (!wordPath || !messagePath) {
        error = "missing word.dat or m.msg";
        return std::nullopt;
    }
    auto words = readFile(*wordPath);
    auto messages = readFile(*messagePath);
    if (!words || !messages) {
        error = "unreadable word.dat or m.msg";
        return std::nullopt;
    }
    constexpr std::size_t kWordLength = 10;
    for (std::size_t at = 0; at < words->size(); at += kWordLength) {
        std::size_t end = std::min(at + kWordLength, words->size());
        while (end > at && ((*words)[end - 1] == ' ' || (*words)[end - 1] == 0)) {
            --end;
        }
        game.wordBytes_.emplace_back(words->begin() + static_cast<std::ptrdiff_t>(at),
                                     words->begin() + static_cast<std::ptrdiff_t>(end));
    }
    const ByteView offsets = game.sss_.chunk(3);
    const std::size_t offsetCount = offsets.size() / 4;
    for (std::size_t i = 0; i + 1 < offsetCount; ++i) {
        const std::size_t begin = std::min<std::size_t>(readU32(offsets, i * 4), messages->size());
        const std::size_t end = std::min<std::size_t>(readU32(offsets, (i + 1) * 4), messages->size());
        game.messageBytes_.emplace_back(messages->begin() + static_cast<std::ptrdiff_t>(begin),
                                        messages->begin() + static_cast<std::ptrdiff_t>(std::max(begin, end)));
    }
    return game;
}

std::optional<std::filesystem::path> GameData::file(const std::string &name) const {
    std::filesystem::path base = directory_;
    std::filesystem::path relative(name);
    for (const auto &part : relative) {
        auto found = findFile(base, part.string());
        if (!found) {
            return std::nullopt;
        }
        base = *found;
    }
    return base;
}

DefaultGame GameData::defaultGame() const {
    DefaultGame game;
    const ByteView events = sss_.chunk(0);
    game.events.resize(events.size() / 32);
    for (std::size_t i = 0; i < game.events.size(); ++i) {
        const std::size_t at = i * 32;
        auto &e = game.events[i];
        e.vanishTime = asSigned(readU16(events, at + 0));
        e.x = readU16(events, at + 2);
        e.y = readU16(events, at + 4);
        e.layer = asSigned(readU16(events, at + 6));
        e.triggerScript = readU16(events, at + 8);
        e.autoScript = readU16(events, at + 10);
        e.state = asSigned(readU16(events, at + 12));
        e.triggerMode = readU16(events, at + 14);
        e.spriteNum = readU16(events, at + 16);
        e.spriteFrames = readU16(events, at + 18);
        e.direction = readU16(events, at + 20);
        e.currentFrame = readU16(events, at + 22);
        e.triggerIdleFrames = readU16(events, at + 24);
        e.spriteOffset = readU16(events, at + 26);
        e.spriteFramesAuto = readU16(events, at + 28);
        e.autoIdleFrames = readU16(events, at + 30);
    }
    const ByteView scenes = sss_.chunk(1);
    for (std::size_t i = 0; i < game.scenes.size() && (i + 1) * 8 <= scenes.size(); ++i) {
        auto &s = game.scenes[i];
        s.mapNum = readU16(scenes, i * 8);
        s.scriptOnEnter = readU16(scenes, i * 8 + 2);
        s.scriptOnTeleport = readU16(scenes, i * 8 + 4);
        s.eventObjectIndex = readU16(scenes, i * 8 + 6);
    }
    const ByteView objects = sss_.chunk(2);
    for (std::size_t i = 0; i < game.objects.size(); ++i) {
        for (std::size_t w = 0; w < kObjectWords; ++w) {
            game.objects[i].data[w] = readU16(objects, (i * kObjectWords + w) * 2);
        }
    }
    const ByteView roles = data_.chunk(3);
    for (std::size_t i = 0; i < game.roles.words.size(); ++i) {
        game.roles.words[i] = readU16(roles, i * 2);
    }
    return game;
}

std::optional<Palette> GameData::palette(int index, bool night) const {
    const ByteView bytes = pat_.chunk(static_cast<std::size_t>(index));
    if (bytes.size() < 768) {
        return std::nullopt;
    }
    const std::size_t base = (night && bytes.size() >= 1536) ? 768 : 0;
    Palette palette;
    for (std::size_t i = 0; i < 256; ++i) {
        palette[i].r = static_cast<std::uint8_t>(bytes[base + i * 3] << 2);
        palette[i].g = static_cast<std::uint8_t>(bytes[base + i * 3 + 1] << 2);
        palette[i].b = static_cast<std::uint8_t>(bytes[base + i * 3 + 2] << 2);
    }
    return palette;
}

std::optional<Bytes> GameData::decompressed(const MkfArchive &archive, int chunk) const {
    if (chunk < 0) {
        return std::nullopt;
    }
    const ByteView bytes = archive.chunk(static_cast<std::size_t>(chunk));
    if (bytes.empty()) {
        return std::nullopt;
    }
    return decompressYj2(bytes);
}

ByteView GameData::messageBytes(std::size_t index) const noexcept {
    return index < messageBytes_.size() ? ByteView(messageBytes_[index]) : ByteView();
}

ByteView GameData::wordBytes(std::size_t index) const noexcept {
    return index < wordBytes_.size() ? ByteView(wordBytes_[index]) : ByteView();
}

std::optional<TileMap> TileMap::load(const GameData &data, int mapNum) {
    if (mapNum <= 0) {
        return std::nullopt;
    }
    auto cells = data.decompressed(data.map(), mapNum);
    const ByteView gop = data.gop().chunk(static_cast<std::size_t>(mapNum));
    if (!cells || gop.empty()) {
        return std::nullopt;
    }
    TileMap map;
    map.cells_.resize(static_cast<std::size_t>(kWidth * kHeight * 2));
    for (std::size_t i = 0; i < map.cells_.size(); ++i) {
        map.cells_[i] = readU32(*cells, i * 4);
    }
    map.tiles_ = Sprite(Bytes(gop.begin(), gop.end()));
    return map;
}

std::uint32_t TileMap::cell(int x, int y, int half) const noexcept {
    return cells_[static_cast<std::size_t>((y * kWidth + x) * 2 + half)];
}

RleBitmap TileMap::tile(int x, int y, int half, int layer) const noexcept {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight || half < 0 || half > 1) {
        return {};
    }
    std::uint32_t d = cell(x, y, half);
    if (layer == 0) {
        return tiles_.frame(static_cast<int>((d & 0xff) | ((d >> 4) & 0x100)));
    }
    d >>= 16;
    return tiles_.frame(static_cast<int>(((d & 0xff) | ((d >> 4) & 0x100))) - 1);
}

bool TileMap::blocked(int x, int y, int half) const noexcept {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight || half < 0 || half > 1) {
        return true;
    }
    return (cell(x, y, half) & 0x2000) != 0;
}

int TileMap::height(int x, int y, int half, int layer) const noexcept {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight || half < 0 || half > 1) {
        return 0;
    }
    std::uint32_t d = cell(x, y, half);
    if (layer != 0) {
        d >>= 16;
    }
    return static_cast<int>((d >> 8) & 0xf);
}

}
