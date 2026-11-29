#include "mkf.hpp"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using swiftpal::resource::MkfArchive;

namespace {

int failures = 0;

void check(bool condition, const std::string &what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
        ++failures;
    }
}

void appendU32(std::vector<std::uint8_t> &bytes, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

void testSynthetic() {
    std::vector<std::uint8_t> bytes;
    appendU32(bytes, 16);
    appendU32(bytes, 19);
    appendU32(bytes, 19);
    appendU32(bytes, 21);
    bytes.insert(bytes.end(), {'a', 'b', 'c', 'x', 'y'});

    auto archive = MkfArchive::parse(bytes);
    check(archive.has_value(), "synthetic archive parses");
    if (!archive) {
        return;
    }
    check(archive->chunkCount() == 3, "synthetic chunk count");
    check(archive->chunkSize(0) == 3 && archive->chunk(0)[2] == 'c', "synthetic chunk 0");
    check(archive->chunkSize(1) == 0 && archive->chunk(1).empty(), "synthetic empty chunk 1");
    check(archive->chunkSize(2) == 2 && archive->chunk(2)[0] == 'x', "synthetic chunk 2");
    check(archive->chunk(3).empty() && archive->chunkSize(3) == 0, "synthetic out of range");
}

void testMalformed() {
    check(!MkfArchive::parse({}).has_value(), "empty input rejected");
    std::vector<std::uint8_t> oversize;
    appendU32(oversize, 8);
    appendU32(oversize, 100);
    check(!MkfArchive::parse(oversize).has_value(), "offset past end rejected");
    std::vector<std::uint8_t> descending;
    appendU32(descending, 12);
    appendU32(descending, 14);
    appendU32(descending, 13);
    descending.insert(descending.end(), {0, 0});
    check(!MkfArchive::parse(descending).has_value(), "descending offsets rejected");
}

void testGameData() {
    const std::vector<std::pair<const char *, std::size_t>> expected = {
        {"Abc.mkf", 154}, {"Ball.mkf", 252}, {"Data.mkf", 15},  {"F.mkf", 19},
        {"Fbp.mkf", 78},  {"Fire.mkf", 55},  {"Gop.mkf", 226},  {"MUS.MKF", 88},
        {"Map.mkf", 226}, {"Mgo.mkf", 637},  {"Pat.mkf", 9},    {"Rgm.mkf", 92},
        {"Rng.mkf", 12},  {"Sounds.mkf", 505}, {"Sss.mkf", 5},
    };
    const std::filesystem::path root = SWIFT_PAL_GAME_DIR;
    for (const auto &[name, count] : expected) {
        auto archive = MkfArchive::load(root / name);
        check(archive.has_value(), std::string(name) + " loads");
        if (archive) {
            check(archive->chunkCount() == count, std::string(name) + " chunk count");
        }
    }
}

}

int main() {
    testSynthetic();
    testMalformed();
    testGameData();
    if (failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("mkf_tests: all checks passed");
    return 0;
}
