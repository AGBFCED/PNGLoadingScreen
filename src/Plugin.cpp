#include "Background.h"
#include "Playback.h"
#include "Skyrim.h"
#include "Tooltips.h"
#include "LoadingText.h"
#include "TooltipOverlay.h"
#include <ShlObj.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <random>
#include <memory>

namespace png {
namespace {
using se::u32;
using Display = void(*)(void*);
std::atomic<Display> displayOriginal{};

fs::path logPath;
void log(const char* format, ...) noexcept {
    if (logPath.empty()) return;
    FILE* out = nullptr;
    if (_wfopen_s(&out, logPath.c_str(), L"ab") || !out) return;
    va_list args;
    va_start(args, format);
    std::fprintf(out, "[%llu ms] ", GetTickCount64());
    std::vfprintf(out, format, args);
    va_end(args);
    std::fputs("\r\n", out);
    std::fclose(out);
}

void startLog() {
    PWSTR documents = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) return;
    fs::path dir(documents);
    CoTaskMemFree(documents);
    logPath = dir / LR"(My Games\Skyrim Special Edition\SKSE\PNGLoadingScreen.log)";
    FILE* out = nullptr;
    if (!_wfopen_s(&out, logPath.c_str(), L"wb") && out) std::fclose(out);
    log("PNGLoadingScreen 0.6.0 / SE 1.5.97");
}

// Install only if the slot is unchanged. Chain earlier menu hooks.
template<class Fn>
bool install(void** slot, Fn original, Fn hook, std::atomic<Fn>& saved) noexcept {
    if (!original || original == hook) return false;
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    saved.store(original);
    auto expected = reinterpret_cast<void*>(original);
    auto previous = InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(hook), expected);
    DWORD unused;
    VirtualProtect(slot, sizeof(void*), old, &unused);
    return previous == expected;
}

struct Player final : se::Sink {
    Background background;
    fs::path current;
    std::vector<fs::path> files;
    std::mt19937 random{GetTickCount()};
    // Image prefetch uses random on a worker. Tooltip selection stays on the render thread.
    std::mt19937 tipRandom{GetTickCount() ^ 0x5734c6b9u};
    std::mt19937 screenRandom{GetTickCount() ^ 0xa63fe21du};
    Rendering rendering = Rendering::minimize;
    int customScreenChance = 50;
    uint64_t lastChoice = 0;
    bool customScreen = false;
    Tooltips tips;
    TooltipOverlay overlay;
    bool useOverlay = true;
    bool overlayFailed = false;
    std::atomic<uint64_t> submissions{0};
    struct Caption {
        ComPtr<ID3D11CommandList> commands;
        uint64_t id{};
        bool masked{};
    };
    const char* selectedTip = nullptr;
    bool tipReported = false;
    se::ReleaseValue releaseValue{};
    // Skyrim may call LoadingMenu::PostDisplay well before the character loads.
    std::atomic<bool> open{false}, inSession{false};
    std::atomic<uint64_t> sequence{1}, frames{0};
    Playback animation;
    Image gifStart;
    uint64_t lastDraw = 0;
    Target previous{};
    enum class Prefetch { idle, busy, ready };
    std::atomic<Prefetch> state{Prefetch::idle};
    Image pending;
    Target requested{};
    fs::path exclude;

    void resetSession() {
        inSession = false;
        animation.stop();
    }

    u32 receive(const se::MenuEvent* event, void*) override {
        if (!event || !event->name) return 0;
        if (event->opening && std::strcmp(event->name, "Main Menu") == 0) {
            resetSession();
            log("Main menu. Waiting for character.");
        } else if (std::strcmp(event->name, "Loading Menu") == 0) {
            if (open.exchange(event->opening) == event->opening) return 0;
            if (event->opening) log("Loading Menu open");
            else {
                animation.stop();
                log("Loading Menu closed. Background draws: %llu. Tooltip overlay submissions: %llu",
                    frames.exchange(0), submissions.exchange(0));
                ++sequence;
            }
        }
        return 0;
    }

    Image choose(Target size, const fs::path& skip) {
        std::shuffle(files.begin(), files.end(), random);
        for (auto it = files.begin(); it != files.end();) {
            if (*it == skip) { ++it; continue; }
            auto image = decode(*it, size, background.canScale);
            if (!image.pixels.empty()) return image;
            log("Skipped unreadable or invalid image: %s", it->filename().u8string().c_str());
            it = files.erase(it);
        }
        return {};
    }

    // One CPU image ahead. Only the render thread creates D3D resources after startup.
    static void CALLBACK prepare(PTP_CALLBACK_INSTANCE, void* param) noexcept {
        auto& self = *static_cast<Player*>(param);
        try {
            self.pending = self.choose(self.requested, self.exclude);
        } catch (...) { self.pending = {}; }
        self.state.store(Prefetch::ready);
    }

    void prefetch() {
        if (state.load() != Prefetch::idle || files.size() < 2) return;
        requested = background.source;
        exclude = current;
        state.store(Prefetch::busy);
        if (!TrySubmitThreadpoolCallback(prepare, this, nullptr)) state.store(Prefetch::idle);
    }

    bool use(Image&& image) {
        if (!background.upload(image)) return false;
        current = image.file;
        gifStart = image.delayMs ? std::move(image) : Image{};
        return true;
    }

    bool initialize(IDXGISwapChain* swap, const Options& options) {
        rendering = options.rendering;
        useOverlay = options.tooltipOverlay;
        log("TooltipRenderer=%s", useOverlay ? "OVERLAY" : "NATIVE");
        customScreenChance = options.customScreenChance;
        releaseValue = reinterpret_cast<se::ReleaseValue>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + se::releaseManaged);
        if (tips.load(options.tooltipFile))
            log("Tooltips.xml: %u configured, %u ignored.", tips.configured, tips.ignored);
        else log("Tooltips.xml missing or invalid. Keeping game text.");
        files = findImages(options.directory());
        if (files.empty()) { log("No PNG/GIF in slots 001..100. Original loading menu retained."); return false; }
        if (!background.initialize(swap, options.qhd)) {
            log("D3D11 initialization failed.");
            return false;
        }
        auto size = background.internal;
        if (!background.canScale) log("Direct-copy mode. Scaling via WIC.");
        log("Swap chain %ux%u format %u. Image %ux%u. Candidates: %zu",
            size.width, size.height, unsigned(size.format), background.source.width,
            background.source.height, files.size());
        return use(choose(background.source, {}));
    }

    // Decide once per eligible menu. Native loads must not consume a prepared
    // image, advance a GIF, alter the current render target or draw a tooltip.
    bool useCustomScreen(uint64_t id) {
        if (lastChoice == id) return customScreen;
        lastChoice = id;
        selectedTip = nullptr;
        tipReported = false;
        overlayFailed = false;
        customScreen = true;
        if (rendering == Rendering::random) {
            const int roll = std::uniform_int_distribution<int>(1, 100)(screenRandom);
            customScreen = roll <= customScreenChance;
            log("Screen: %s (custom chance=%d%%, roll=%d)",
                customScreen ? "custom" : "game", customScreenChance, roll);
        }
        return customScreen;
    }

    void display(void* menu, se::LoadingText& text, Caption& caption) noexcept {
        if (!inSession.load() || !open.load()) return;
        try {
            const auto id = sequence.load();
            if (!useCustomScreen(id)) return;
            const bool first = id != lastDraw;
            if (first) {
                bool changed = false;
                if (lastDraw && state.load() == Prefetch::ready) {
                    changed = use(std::move(pending));
                    pending = {};
                    state.store(Prefetch::idle);
                }
                if (gifStart.delayMs) {
                    if (lastDraw && !changed) background.update(gifStart);
                    if (!animation.start(gifStart, background.source, background.canScale, GetTickCount64()))
                        log("GIF worker unavailable. Using first frame.");
                }
                Tooltips::Roll roll;
                selectedTip = tips.pick(current, tipRandom, &roll);
                lastDraw = id;
                if (roll.value)
                    log("Tooltip for %s: %s (custom chance=%d%%, roll=%d)",
                        current.filename().u8string().c_str(), selectedTip ? "custom" : "game",
                        roll.chance, roll.value);
                else log("Tooltip for %s: game (no configured text)", current.filename().u8string().c_str());
            } else if (gifStart.delayMs) {
                auto next = animation.poll(GetTickCount64());
                if (!next.pixels.empty()) background.update(next);
            }
            if (!inSession.load() || !open.load() || sequence.load() != id) {
                animation.stop();
                return;
            }
            // Keep this frame's UI target only until the caption is submitted.
            auto surface = background.destination();
            const bool painted = background.paint(surface);
            if (painted) ++frames;
            if (painted && selectedTip) {
                if (useOverlay && !overlayFailed) {
                    caption.commands = overlay.record(background, surface, selectedTip);
                    if (caption.commands) {
                        caption.id = id;
                        caption.masked = text.show(menu, " ");
                    } else {
                        overlayFailed = true;
                        tipReported = false;
                        log("Tooltip overlay unavailable. Using native field for this load.");
                    }
                }
                if (!caption.commands) {
                    const bool applied = text.show(menu, selectedTip);
                    if (!tipReported && applied) {
                        log("Native tooltip field write accepted. Visibility unknown.");
                        tipReported = true;
                    } else if (!applied && first) log("Loading text field not ready. Retrying.");
                }
            }
            if (first || previous != surface.size) {
                previous = surface.size;
                log("%s %s before UI. Target %ux%u format %u (%s), menu event %s",
                    painted ? "Drew" : "Failed to draw", current.filename().u8string().c_str(),
                    previous.width, previous.height, unsigned(previous.format),
                    surface.bound ? "bound" : "swap chain", open.load() ? "received" : "pending");
            }
            if (first) prefetch();
        } catch (...) { log("Background unavailable. Drawing original loading UI."); }
    }

    void finish(const Caption& caption) noexcept {
        if (!caption.commands || !open.load() || !inSession.load() || sequence.load() != caption.id) return;
        background.context->ExecuteCommandList(caption.commands.Get(), TRUE);
        ++submissions;
        if (!tipReported) {
            log("Tooltip overlay submitted after UI at %ux%u. Native field: %s.",
                previous.width, previous.height, caption.masked ? "masked" : "unavailable");
            tipReported = true;
        }
    }
};

// SKSE keeps the DLL, event sink and hook for the entire game process.
std::atomic<Player*> active{};
void onDisplay(void* menu) {
    auto player = active.load();
    Player::Caption caption;
    {
        se::LoadingText text(player ? player->releaseValue : nullptr);
        if (player) player->display(menu, text, caption);
        displayOriginal.load()(menu);
    }
    if (player) player->finish(caption);
}

bool activate(IDXGISwapChain* chain, const Options& options, void* dispatcher,
              se::Register subscribe, se::Screens* screens, void** menuTable, Display vanilla) {
    if (!options.enabled || !chain || !dispatcher || !subscribe || active.load()) return false;
    auto player = std::make_unique<Player>();
    if (!player->initialize(chain, options)) return false;
    auto original = reinterpret_cast<Display>(menuTable[6]);
    if (!install(menuTable + 6, original, onDisplay, displayOriginal)) return false;
    auto instance = player.release();
    active.store(instance);
    subscribe(dispatcher, instance);
    log("LoadingMenu hook: %s. Native UI enabled. No Present or ResizeBuffers hook.",
        original == vanilla ? "native" : "chained");
    if (options.rendering == Rendering::minimize)
        log("Minimize ON. Loading NIFs removed: %u", se::suppressModels(screens));
    else if (options.rendering == Rendering::random)
        log("RANDOM. Custom screen chance=%d%%. Original models unchanged.", options.customScreenChance);
    else log("Minimize OFF. Original models unchanged.");
    return true;
}

void message(se::Message* msg) noexcept {
    if (!msg) return;
    if (auto player = active.load()) {
        if (msg->type == se::preLoadGame || msg->type == se::newGame) {
            player->inSession = true;
            log(msg->type == se::newGame ? "SKSE NewGame" : "SKSE PreLoadGame");
        } else if (msg->type == se::postLoadGame && !msg->data) {
            // SKSE passes the success flag as the pointer value, never dereference it.
            player->resetSession();
            log("Load failed. Waiting for character.");
        }
        return;
    }
    if (msg->type != se::dataLoaded) return;
    try {
        startLog();
        wchar_t exe[32768]{};
        const DWORD len = GetModuleFileNameW(nullptr, exe, 32768);
        if (!len || len >= 32768) return;
        auto options = readOptions(fs::path(exe).parent_path() / L"Data");
        if (!options.enabled) { log("Disabled."); return; }
        log("Folder: %s", options.directory().u8string().c_str());
        log("Detected: SSEDisplayTweaks=%d SkyrimUpscaler=%d LoadingMenuOverhaul=%d",
            GetModuleHandleW(L"SSEDisplayTweaks.dll") != nullptr,
            GetModuleHandleW(L"SkyrimUpscaler.dll") != nullptr,
            GetModuleHandleW(L"LoadingMenuOverhaul.dll") != nullptr);
        const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        auto table = reinterpret_cast<void**>(base + se::loadingMenuTable);
        if (table[-1] != reinterpret_cast<void*>(base + se::loadingMenuRTTI)) {
            log("Unexpected LoadingMenu vtable. Inactive.");
            return;
        }
        auto manager = *reinterpret_cast<std::byte**>(base + se::menuManager);
        auto data = *reinterpret_cast<std::byte**>(base + se::dataHandler);
        auto swap = *reinterpret_cast<IDXGISwapChain**>(base + se::renderer + 0x70);
        auto screens = data ? reinterpret_cast<se::Screens*>(data + 0x10 + 81 * sizeof(se::Screens)) : nullptr;
        bool ok = activate(swap, options, manager ? manager + 8 : nullptr,
                           reinterpret_cast<se::Register>(base + se::addSink), screens, table,
                           reinterpret_cast<Display>(base + se::postDisplay));
        log(ok ? "Active." : "Inactive. Check folder, PNG format and renderer.");
    } catch (const std::exception& ex) { log("Initialization error: %s", ex.what()); }
      catch (...) { log("Initialization error."); }
}
}
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const se::Interface* skse, se::PluginInfo* info) {
    if (!skse || !info) return false;
    *info = {1, "PNGLoadingScreen", 0x00000600};
    return !skse->isEditor && skse->game == se::runtime;
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const se::Interface* skse) {
    if (!skse || skse->isEditor || skse->game != se::runtime || !skse->query || !skse->handle) return false;
    auto bus = static_cast<se::Messaging*>(skse->query(se::messagingID));
    return bus && bus->version >= 1 && bus->listen &&
           bus->listen(skse->handle(), "SKSE", png::message);
}
