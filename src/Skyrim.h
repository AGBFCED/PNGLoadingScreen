#pragma once
#include <cstddef>
#include <cstdint>

// Only the fields used by this plugin. Steam x64, SKSE64 2.0.20 and 2.2.6.
namespace se {
using u32 = std::uint32_t;
constexpr u32 runtime = 0x01050610;
constexpr u32 aeRuntime = 0x01064920;
constexpr u32 pluginVersion = 0x00000A00;

// SKSEPluginVersionData v1, explicit runtime list, no version-independent flags.
struct VersionData {
    u32 dataVersion, pluginVersion;
    char name[256], author[256], support[252];
    u32 independenceEx, independence, compatible[16], required;
};
static_assert(sizeof(VersionData) == 848 && offsetof(VersionData, compatible) == 780);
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

struct Addresses {
    u32 game;
    const char* version;
    u32 menuManager, addSink, dataHandler, renderer, menuType, releaseManaged, invokeMember;
};
// Relative addresses for each exact Steam runtime. SKSE GameMenus.h,
// GameEvents.h, GameData.cpp, NiRenderer.cpp, GameRTTI.inl and ScaleformValue.h.
inline constexpr Addresses se97{runtime, "1.5.97", 0x01EBEB20, 0x0056B600, 0x01EBE428,
    0x03028490, 0x01E7F4B8, 0x00ECB0E0, 0x00ECA860};
inline constexpr Addresses ae1170{aeRuntime, "1.6.1170", 0x020F6A00, 0x005DC8C0, 0x020F6320,
    0x032887C0, 0x020A8CC8, 0x00FAC750, 0x00FAC020};
constexpr const Addresses* addresses(u32 game) {
    return game == runtime ? &se97 : game == aeRuntime ? &ae1170 : nullptr;
}
}
