#pragma once

#include "audio.hpp"
#include "clock.hpp"
#include "font.hpp"
#include "gamedata.hpp"
#include "io.hpp"
#include "state.hpp"
#include "surface.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace swiftpal::engine {

using Nanos = std::int64_t;
using renderer::Text;

struct StopRequested {};

struct MenuEntry {
    int word = 0;
    int x = 0;
    int y = 0;
};

resource::Palette scaledPalette(const resource::Palette &palette, int level);

struct ObjectRange {
    int first = 0;
    int last = 0;
};

class Game {
public:
    Game(resource::GameData data, std::filesystem::path saveDirectory, TimeSource *time, std::uint32_t seed);
    ~Game();

    void setMessage(std::size_t index, Text text);
    void setWord(std::size_t index, Text text);
    void setGlyph(char32_t codepoint, int width, std::span<const std::uint16_t> rows);

    void start();
    void requestStop();
    void stop();
    bool finished() const { return finished_.load(); }

    Input &input() { return input_; }
    FrameOutput &output() { return output_; }
    Mixer &mixer() { return mixer_; }
    const resource::GameData &data() const noexcept { return data_; }

private:
    void run();

    // startup.cpp
    void gameCycle();
    void titleScreen();
    int openingMenu();
    std::optional<int> chooseSlot(int initial);

    // present.cpp
    Nanos now() const;
    void checkStop();
    void sleepMs(int ms);
    void waitUntil(Nanos deadline);
    void deadlineWait(Nanos &deadline);
    void present();
    void publishVideoFrame(const std::uint32_t *pixels);
    void clearPresses() { input_.clear(); }
    std::uint32_t takePresses() { return input_.take(); }
    std::uint32_t peekPresses() { return input_.peek(); }
    int random(int low, int high);

    // palette.cpp
    void installPalette(int index, bool night);
    void fadeOut(int delay);
    void fadeIn(int index, bool night, int delay);
    void fadeColor(int delay, int color, bool fromColor);

    // save.cpp
    void newGame();
    std::filesystem::path slotPath(int slot) const;
    bool slotExists(int slot) const;
    bool saveGame(int slot);
    bool loadGame(int slot);

    // world.cpp
    void mainLoop();
    void worldUpdate(bool triggers);
    void search();
    void resourceStep();
    void loadScene();
    void loadPartySprites();
    resource::Scene &sceneRecord(int scene);
    ObjectRange sceneObjects();
    bool validObject(int number) const;
    resource::EventObject &object(int number);
    const resource::Sprite *objectSprite(int number);

    // render.cpp
    void compose();
    void drawMapLayer(int layer);
    void applyWave();
    void drawSprites();

    // movement.cpp
    bool blocked(int x, int y, bool checkObjects, int excluded, bool rangeCheck);
    bool blockedByMap(int x, int y) { return blocked(x, y, false, 0, false); }
    int partyX() const { return state_.cameraX + state_.anchorX; }
    int partyY() const { return state_.cameraY + state_.anchorY; }
    void pushFootstep(Footstep step);
    void recordFootstep();
    void walkParty(int direction);
    void walkingPose();
    void standingPose();
    int walkFrames(int role) const;
    void objectStep(int number, int speed);
    bool objectWalkTo(int number, int x, int y, int half, int speed);
    void partyWalkTo(int x, int y, int half, int speed);
    void partyRide(int carrier, int x, int y, int half, int speed);
    void chase(int chaser, int speed, int range, bool floating);
    void placeParty(int x, int y, int half);

    // script.cpp
    std::uint16_t runTrigger(std::uint16_t start, std::uint16_t objectNumber);
    std::uint16_t runAuto(std::uint16_t start, std::uint16_t objectNumber);
    struct Step {
        enum Kind { Next, Jump, Retry } kind = Next;
        std::uint16_t address = 0;
    };
    Step interpret(const resource::Instruction &instruction, std::uint16_t address, int current);
    void addItem(int item, int amount);
    int itemCount(int item) const;
    bool adjustHpMp(int role, int deltaHp, int deltaMp);
    bool revive(int role, int tenths);

    // dialog.cpp
    void beginDialog(Placement placement, int color, int face, int movie);
    void showMessage(int index);
    int layoutLine(const Text &text, int x, int y, bool windowed);
    void clearDialog(bool wait);
    void endDialog();
    void dialogKeyWait(double limit);
    void resetDialog();

    // ui.cpp
    const Text &word(int index) const;
    const Text &message(int index) const;
    int drawText(std::span<const char32_t> text, int x, int y, int color, bool shadow);
    int textWidth(std::span<const char32_t> text) const { return glyphs_.width(text); }
    void drawFramedBox(int x, int y, int rows, int columns);
    void drawSingleLineBox(int x, int y, int length);
    int menuColumns(std::span<const int> words) const;
    int highlightColor(Nanos entered) const;
    int selectFromList(std::span<const MenuEntry> entries, int initial, bool cancelAllowed);
    bool confirmYesNo();

    // menu.cpp
    friend class MenuRunner;
    void mainMenu();

    // video.cpp
    bool playVideo(const std::string &name);

    // sound.cpp
    void requestMusic(int number, bool loop);
    void setMusicOption(bool on);
    void playSound(int number);

    resource::GameData data_;
    std::filesystem::path saveDirectory_;
    TimeSource *time_ = nullptr;
    std::mt19937 generator_;

    std::vector<Text> messages_;
    std::vector<Text> words_;
    renderer::GlyphTable glyphs_;
    resource::Sprite uiSprite_;
    resource::Sprite iconSprite_;

    Input input_;
    FrameOutput output_;
    Mixer mixer_;
    std::thread thread_;
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> finished_{false};

    SavedState state_;
    resource::EventObject scratch_;
    DialogState dialog_;

    int wavePhase_ = 0;
    int shakeFrames_ = 0;
    int shakeAmplitude_ = 0;
    int walkPhase_ = 0;
    int activeMusic_ = -1;
    bool musicOption_ = true;
    bool soundOption_ = true;
    bool successFlag_ = true;
    bool sceneEntryPending_ = false;
    bool fadeInPending_ = false;
    bool sceneReloadPending_ = false;
    bool partySpriteReloadPending_ = false;
    bool restartRequest_ = false;
    bool quitRequest_ = false;
    int mainMenuCursor_ = 0;
    int systemMenuCursor_ = 0;
    int rememberedSlot_ = 1;

    renderer::Surface canvas_;
    renderer::Surface savedScreen_;
    resource::Palette basePalette_{};
    resource::Palette displayPalette_{};
    std::vector<std::uint32_t> frame_;

    std::optional<resource::TileMap> map_;
    std::vector<resource::Sprite> sceneSprites_;
    std::array<resource::Sprite, kPartySlots> partySprites_;
    std::map<int, std::shared_ptr<const SampleBuffer>> soundCache_;
};

}
