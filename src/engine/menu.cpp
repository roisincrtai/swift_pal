#include "game.hpp"

#include "engine.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace swiftpal::engine {

namespace {

using resource::RoleField;

Text asciiText(const std::string &ascii) {
    return Text(ascii.begin(), ascii.end());
}

struct ListEntry {
    int word = 0;
    int count = -1;
};

}

class MenuRunner {
public:
    explicit MenuRunner(Game &game) : game_(game) {}

    void moneyBox() {
        game_.drawSingleLineBox(0, 0, 5);
        game_.drawText(game_.word(21), 10, 10, 0, false);
        const Text amount = asciiText(std::to_string(game_.state_.money));
        game_.drawText(amount, 82 - game_.textWidth(amount), 10, 0, false);
    }

    void mainMenu() {
        const renderer::Surface scene = game_.canvas_;
        static constexpr int kWords[] = {3, 4, 5, 6};
        for (;;) {
            game_.canvas_ = scene;
            moneyBox();
            game_.drawFramedBox(3, 37, 3, game_.menuColumns(kWords));
            const MenuEntry entries[] = {{3, 16, 50}, {4, 16, 68}, {5, 16, 86}, {6, 16, 104}};
            const int choice = game_.selectFromList(entries, game_.mainMenuCursor_, true);
            if (choice < 0) {
                game_.canvas_ = scene;
                game_.present();
                game_.clearPresses();
                return;
            }
            game_.mainMenuCursor_ = choice;
            const renderer::Surface menu = game_.canvas_;
            bool closeAll = false;
            switch (choice) {
            case 0:
                statusScreen();
                break;
            case 1:
                magicList(menu);
                break;
            case 2:
                itemList();
                break;
            default:
                closeAll = systemMenu(menu);
                break;
            }
            if (closeAll || game_.restartRequest_ || game_.quitRequest_) {
                game_.clearPresses();
                return;
            }
        }
    }

private:
    bool systemMenu(const renderer::Surface &menu) {
        static constexpr int kWords[] = {11, 12, 13, 14, 15};
        for (;;) {
            game_.canvas_ = menu;
            game_.drawFramedBox(40, 60, 4, game_.menuColumns(kWords));
            MenuEntry entries[5];
            for (int i = 0; i < 5; ++i) {
                entries[i] = {kWords[i], 53, 72 + 18 * i};
            }
            const int choice = game_.selectFromList(entries, game_.systemMenuCursor_, true);
            if (choice < 0) {
                return false;
            }
            game_.systemMenuCursor_ = choice;
            switch (choice) {
            case 0:
                if (const std::optional<int> slot = game_.chooseSlot(game_.rememberedSlot_)) {
                    game_.rememberedSlot_ = *slot;
                    game_.saveGame(*slot);
                    return true;
                }
                break;
            case 1:
                if (const std::optional<int> slot = game_.chooseSlot(game_.rememberedSlot_)) {
                    if (game_.loadGame(*slot)) {
                        game_.rememberedSlot_ = *slot;
                        return true;
                    }
                }
                break;
            case 2:
                if (const std::optional<bool> on = chooseOnOff(game_.musicOption_)) {
                    game_.setMusicOption(*on);
                }
                break;
            case 3:
                if (const std::optional<bool> on = chooseOnOff(game_.soundOption_)) {
                    game_.soundOption_ = *on;
                }
                break;
            default:
                if (game_.confirmYesNo()) {
                    game_.requestMusic(0, false);
                    game_.fadeOut(2);
                    game_.quitRequest_ = true;
                    return true;
                }
                break;
            }
        }
    }

    std::optional<bool> chooseOnOff(bool current) {
        const renderer::Surface saved = game_.canvas_;
        static constexpr int kWords[] = {17, 18};
        game_.drawFramedBox(133, 122, 1, game_.menuColumns(kWords));
        const MenuEntry entries[] = {{17, 146, 135}, {18, 146, 153}};
        const int choice = game_.selectFromList(entries, current ? 1 : 0, true);
        game_.canvas_ = saved;
        game_.present();
        if (choice < 0) {
            return std::nullopt;
        }
        return choice == 1;
    }

    void statusScreen() {
        const renderer::Surface saved = game_.canvas_;
        const auto background = game_.data_.decompressed(game_.data_.fbp(), 0);
        const resource::PlayerRoles &roles = game_.state_.tables.roles;
        const int last = game_.state_.lastMember;
        int member = 0;
        game_.clearPresses();
        for (;;) {
            if (background) {
                game_.canvas_.blitRaw(*background);
            } else {
                game_.canvas_.fill(0);
            }
            const int role = game_.state_.slots[static_cast<std::size_t>(member)].role;
            auto field = [&](RoleField f) { return static_cast<int>(roles.at(f, role)); };
            game_.drawText(game_.word(field(RoleField::Name)), 8, 8, 0x4f, true);
            auto pair = [&](RoleField value, RoleField maximum) {
                return std::to_string(field(value)) + "/" + std::to_string(field(maximum));
            };
            const struct {
                int label;
                std::string value;
                int x;
                int y;
            } rows[] = {
                {48, std::to_string(field(RoleField::Level)), 8, 34},
                {49, pair(RoleField::Hp, RoleField::MaxHp), 8, 52},
                {50, pair(RoleField::Mp, RoleField::MaxMp), 8, 70},
                {51, std::to_string(field(RoleField::AttackStrength)), 8, 88},
                {52, std::to_string(field(RoleField::MagicStrength)), 96, 88},
                {53, std::to_string(field(RoleField::Defense)), 8, 106},
                {54, std::to_string(field(RoleField::Dexterity)), 96, 106},
                {55, std::to_string(field(RoleField::FleeRate)), 8, 124},
            };
            for (const auto &row : rows) {
                game_.drawText(game_.word(row.label), row.x, row.y, 0xbb, true);
                game_.drawText(asciiText(row.value), row.x + 44, row.y, 0x4f, true);
            }
            static constexpr int kPlaces[6][2] = {{190, 0}, {248, 40}, {252, 102}, {202, 134}, {142, 142}, {82, 126}};
            for (int i = 0; i < 6; ++i) {
                const int item = roles.at(static_cast<int>(RoleField::Equipment) + i, role);
                if (item == 0) {
                    continue;
                }
                const int bx = kPlaces[i][0];
                const int by = kPlaces[i][1];
                if (item < resource::kObjectCount) {
                    const int chunk = game_.state_.tables.objects[static_cast<std::size_t>(item)].data[0];
                    const resource::RleBitmap picture(game_.data_.ball().chunk(static_cast<std::size_t>(chunk)));
                    if (picture.valid()) {
                        game_.canvas_.blit(picture, bx + 1, by + 1);
                    }
                }
                const Text &name = game_.word(item);
                game_.drawText(name, bx + 24 - game_.textWidth(name) / 2, by + 30, 0xbe, true);
            }
            game_.present();

            game_.clearPresses();
            std::uint32_t pressed = 0;
            while (pressed == 0) {
                game_.sleepMs(20);
                pressed = game_.takePresses();
            }
            if (pressed & (KeySearch | KeyMenu)) {
                break;
            }
            if (pressed & (KeyRight | KeyDown)) {
                member = member >= last ? 0 : member + 1;
            } else if (pressed & (KeyLeft | KeyUp)) {
                member = member <= 0 ? last : member - 1;
            }
        }
        game_.canvas_ = saved;
        game_.present();
        game_.clearPresses();
    }

    void magicList(const renderer::Surface &menu) {
        const int last = game_.state_.lastMember;
        const resource::PlayerRoles &roles = game_.state_.tables.roles;
        int member = 0;
        if (last != 0) {
            game_.canvas_ = menu;
            std::vector<int> words;
            std::vector<MenuEntry> entries;
            for (int i = 0; i <= last; ++i) {
                const int role = game_.state_.slots[static_cast<std::size_t>(i)].role;
                const int name = roles.at(RoleField::Name, role);
                words.push_back(name);
                entries.push_back({name, 58, 72 + 18 * i});
            }
            game_.drawFramedBox(45, 59, last, game_.menuColumns(words));
            member = game_.selectFromList(entries, 0, true);
            if (member < 0) {
                return;
            }
        }
        const int role = game_.state_.slots[static_cast<std::size_t>(member)].role;
        std::vector<ListEntry> list;
        for (int i = 0; i < 32; ++i) {
            const int magic = roles.at(static_cast<int>(RoleField::Magic) + i, role);
            if (magic != 0) {
                list.push_back({magic, -1});
            }
        }
        listView(list);
    }

    void itemList() {
        std::vector<ListEntry> list;
        for (const InventorySlot &slot : game_.state_.inventory) {
            if (slot.item != 0 && slot.count > 0) {
                list.push_back({slot.item, slot.count});
            }
        }
        listView(list);
    }

    void listView(const std::vector<ListEntry> &list) {
        const renderer::Surface saved = game_.canvas_;
        const int size = static_cast<int>(list.size());
        int index = 0;
        int firstRow = 0;
        const Nanos entered = game_.now();
        game_.clearPresses();
        for (;;) {
            const int highlight = game_.highlightColor(entered);
            game_.canvas_ = saved;
            game_.drawFramedBox(2, 0, 7, 16);
            if (size > 0) {
                const int row = index / 2;
                if (row < firstRow) {
                    firstRow = row;
                } else if (row >= firstRow + 8) {
                    firstRow = row - 7;
                }
                for (int r = 0; r < 8; ++r) {
                    for (int c = 0; c < 2; ++c) {
                        const int at = (firstRow + r) * 2 + c;
                        if (at >= size) {
                            continue;
                        }
                        const ListEntry &entry = list[static_cast<std::size_t>(at)];
                        const int x = 15 + 150 * c;
                        const int y = 13 + 18 * r;
                        game_.drawText(game_.word(entry.word), x, y, at == index ? highlight : 0x4f, true);
                        if (entry.count >= 0) {
                            const Text count = asciiText(std::to_string(entry.count));
                            game_.drawText(count, x + 120 - game_.textWidth(count), y, 0xbb, true);
                        }
                    }
                }
            }
            game_.present();
            game_.sleepMs(40);
            const std::uint32_t pressed = game_.takePresses();
            if (pressed & (KeySearch | KeyMenu)) {
                break;
            }
            if (size == 0) {
                continue;
            }
            if (pressed & KeyRight) {
                index = std::min(index + 1, size - 1);
            } else if (pressed & KeyLeft) {
                index = std::max(index - 1, 0);
            } else if (pressed & KeyDown) {
                index = std::min(index + 2, size - 1);
            } else if (pressed & KeyUp) {
                index = std::max(index - 2, 0);
            }
        }
        game_.canvas_ = saved;
        game_.present();
        game_.clearPresses();
    }

    Game &game_;
};

void Game::mainMenu() {
    MenuRunner(*this).mainMenu();
}

}
