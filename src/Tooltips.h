#pragma once
#include "Images.h"
#include <array>
#include <random>
#include <string>
#include <string_view>

namespace png {
struct Tooltips {
    struct Roll {
        int chance = 0;
        int value = 0;
    };
    struct Entry {
        int chance = 0;
        std::vector<std::string> lines;
        GifLayout layout;
        bool defined = false;
        bool inherited = true;
        unsigned ordinal = 0;
    };
    std::array<Entry, 101> entries{};
    unsigned configured = 0;
    unsigned ignored = 0;
    unsigned invalidLayouts = 0;
    int defaultChance = 100;
    bool duplicates = false;
    bool readXml(std::string_view xml) noexcept;
    GifLayout layoutFor(const fs::path& file) const;
    bool load(const fs::path& path) noexcept;
    const char* pick(const fs::path& file, std::mt19937& rng, Roll* result = nullptr) const;
};
}
