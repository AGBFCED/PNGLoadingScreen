#pragma once
#include <cstddef>
#include <cstdint>

// Only the fields used by this plugin. SKSE64 2.0.20 and Skyrim SE 1.5.97 (x64).
namespace se {
using u32 = std::uint32_t;
constexpr u32 runtime = 0x01050610;
constexpr u32 messagingID = 5;
constexpr u32 preLoadGame = 2;
constexpr u32 postLoadGame = 3;
constexpr u32 newGame = 7;
constexpr u32 dataLoaded = 8;
struct PluginInfo { u32 infoVersion; const char* name; u32 version; };
struct Interface {
    u32 skse, game, editor, isEditor;
    void* (*query)(u32);
    u32 (*handle)();
};
struct Message { const char* sender; u32 type, size; void* data; };
struct Messaging {
    u32 version;
    bool (*listen)(u32, const char*, void (*)(Message*));
};
struct MenuEvent { const char* name; bool opening; };
struct Sink {
    virtual ~Sink() = default;
    virtual u32 receive(const MenuEvent*, void*) = 0;
};
using Register = void (*)(void*, Sink*);

struct NifData { void* model; };
struct LoadScreen {
    std::byte padding[0x1a];
    std::uint8_t formType;
    std::byte rest[0x0d];
    NifData* nif;
};
struct Screens {
    LoadScreen** data;
    u32 capacity, padding, count, padding2;
};
static_assert(sizeof(void*) == 8 && sizeof(Screens) == 0x18);
static_assert(offsetof(LoadScreen, nif) == 0x28 && offsetof(MenuEvent, opening) == 8);

// DataHandler::arrLSCR, form type 81. Leave the owning NIF data, forms,
// conditions, and shared model objects intact. No changes to plugins or saves.
inline u32 suppressModels(Screens* screens) noexcept {
    if (!screens || !screens->data || screens->count > screens->capacity ||
        screens->count > 1000000) return 0;
    u32 changed = 0;
    for (u32 i = 0; i < screens->count; ++i) {
        auto form = screens->data[i];
        if (form && form->formType == 81 && form->nif && form->nif->model) {
            form->nif->model = nullptr;
            ++changed;
        }
    }
    return changed;
}

constexpr uintptr_t menuManager = 0x01EBEB20;
constexpr uintptr_t addSink = 0x0056B600;
constexpr uintptr_t dataHandler = 0x01EBE428;
constexpr uintptr_t renderer = 0x03028490;
constexpr uintptr_t loadingMenuTable = 0x016B5038;
constexpr uintptr_t loadingMenuRTTI = 0x019191D8;
constexpr uintptr_t postDisplay = 0x0051E7F0;
constexpr uintptr_t releaseManaged = 0x00ECB0E0;
constexpr uintptr_t invokeMember = 0x00ECA860; // GFxValue::ObjectInterface::Invoke
}
