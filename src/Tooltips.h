#pragma once
#include "Images.h"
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
        int speed = 100;
        bool defined = false;
        bool inherited = true;
        unsigned ordinal = 0;
    };
    static constexpr size_t maxBytes = 8 * 1024 * 1024;
    std::vector<Entry> entries = std::vector<Entry>(maxSlot + 1);
    unsigned configured = 0;
    unsigned ignored = 0;
    unsigned invalidLayouts = 0, invalidSpeeds = 0;
    int defaultChance = 100;
    bool duplicates = false;
    bool readXml(std::string_view xml) noexcept;
    int speedFor(const fs::path& file) const;
    GifLayout layoutFor(const fs::path& file) const;
    bool load(const fs::path& path) noexcept;
    const char* pick(const fs::path& file, std::mt19937& rng, Roll* result = nullptr) const;
};
}
