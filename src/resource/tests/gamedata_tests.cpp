#include "gamedata.hpp"
#include "yj2.hpp"

#include <cstdio>
#include <string>

using namespace swiftpal::resource;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
        ++failures;
    }
}

bool spriteIsConsistent(const Sprite &sprite) {
    const int frames = sprite.frameCount();
    if (frames <= 0) {
        return false;
    }
    int valid = 0;
    for (int i = 0; i < frames; ++i) {
        RleBitmap frame = sprite.frame(i);
        if (frame.valid() && frame.width() <= 640 && frame.height() <= 480) {
            ++valid;
        }
    }
    return valid > 0;
}

}

int main() {
    std::string error;
    auto game = GameData::load(SWIFT_PAL_GAME_DIR, error);
    check(game.has_value(), "game data loads: " + error);
    if (!game) {
        return 1;
    }

    DefaultGame start = game->defaultGame();
    check(start.events.size() > 100, "event objects present");
    check(game->script().size() > 1000, "script entries present");
    check(start.scenes[0].mapNum > 0, "scene 1 has a map");
    check(game->messageCount() > 1000, "messages present");
    check(game->wordCount() >= 565, "words present");
    check(start.roles.at(RoleField::SceneSprite, 0) > 0, "hero has a scene sprite");

    for (int p = 0; p < 9; ++p) {
        check(game->palette(p, false).has_value(), "palette " + std::to_string(p));
    }

    int mgoDecoded = 0;
    int mgoSprites = 0;
    for (std::size_t i = 0; i < game->mgo().chunkCount(); ++i) {
        if (game->mgo().chunkSize(i) < 4) {
            continue;
        }
        auto bytes = decompressYj2(game->mgo().chunk(i));
        check(bytes.has_value(), "mgo chunk " + std::to_string(i) + " decompresses");
        if (bytes) {
            ++mgoDecoded;
            if (spriteIsConsistent(Sprite(*bytes))) {
                ++mgoSprites;
            }
        }
    }
    check(mgoDecoded > 500, "most mgo chunks decompress");
    check(mgoSprites * 10 >= mgoDecoded * 9, "mgo chunks are sprites");

    auto map = TileMap::load(*game, start.scenes[0].mapNum);
    check(map.has_value(), "scene 1 map loads");
    if (map) {
        check(map->tile(0, 0, 0, 0).valid(), "map base tile exists");
    }

    for (int n : {2, 3, 4}) {
        auto fbp = game->decompressed(game->fbp(), n);
        check(fbp.has_value() && fbp->size() >= 64000, "fbp " + std::to_string(n) + " is a 320x200 image");
    }

    auto ui = game->data().chunk(9);
    check(spriteIsConsistent(Sprite(Bytes(ui.begin(), ui.end()))), "ui sprite in data.mkf 9");

    if (failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("gamedata_tests: all checks passed (%d mgo sprites, %zu scripts, %zu messages)\n", mgoSprites,
                game->script().size(), game->messageCount());
    return 0;
}
