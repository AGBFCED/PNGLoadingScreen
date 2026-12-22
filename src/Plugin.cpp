#include "Background.h"
#include "Playback.h"
#include "Skyrim.h"
#include "Runtime.h"
#include "Tooltips.h"
#include "LoadingText.h"
#include "Editor.h"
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
const se::Addresses* runtimeInfo = nullptr;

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
    log("PNGLoadingScreen 0.11.0-rc1 / Steam %s", runtimeInfo->version);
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
    Updates edits{};
    Editor editor;
    GifLayout layout;
    se::LoadingText text;
    se::InvokeValue invokeValue{};
    se::ReleaseValue releaseValue{};
    const char* selectedTip = nullptr;
    using Result = se::LoadingText::Result;
    Result lastResult = Result::idle;
    using Fader = se::LoadingText::Fader;
    Fader lastFader = Fader::unknown;
    std::atomic<uint64_t> verified{0}, writes{0};
    // Skyrim may call LoadingMenu::PostDisplay well before the character loads.
    std::atomic<bool> open{false}, inSession{false}, modelsSuppressed{false};
    std::atomic<uint64_t> sequence{1}, frames{0};
    Playback animation;
    Image gifStart;
    int gifSpeed = 100;
    uint64_t lastDraw = 0;
    Target previous{};
    Background::Observation lastObserved{};
    unsigned observedChanges = 0;
    std::atomic<uint64_t> skippedUi{0};
    std::atomic<uint64_t> gpuBusy{0};
    std::atomic_flag renderingFrame = ATOMIC_FLAG_INIT;
    HRESULT gpuFailure = S_OK;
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
                ++sequence;
                animation.stop();
                if (inSession && !frames.load() && modelsSuppressed)
                    log("No custom draw with models suppressed. Check UI-copy and graphics status.");
                if (background.uiCopy)
                    log("UI-copy skipped frames: %llu. GPU busy skips: %llu", skippedUi.exchange(0),gpuBusy.exchange(0));
                log("Loading Menu closed. Background draws: %llu. Native tip writes: %llu, matching reads: %llu",
                    frames.exchange(0), writes.exchange(0), verified.exchange(0));
            }
        }
        return 0;
    }

    Image choose(Target size, const fs::path& skip) {
        std::shuffle(files.begin(), files.end(), random);
        for (auto it = files.begin(); it != files.end();) {
            if (*it == skip) { ++it; continue; }
            auto image = decode(*it, size, background.canScale, tips.layoutFor(*it));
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
        layout = tips.layoutFor(current);
        gifSpeed = tips.speedFor(current);
        gifStart = image.delayMs ? std::move(image) : Image{};
        return true;
    }

    bool initialize(IDXGISwapChain* swap, const Options& options, const se::Addresses& game, bool upscaler) {
        rendering = options.rendering;
        log("Native tooltips only. Legacy TooltipRenderer ignored.");
        invokeValue = reinterpret_cast<se::InvokeValue>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + game.invokeMember);
        customScreenChance = options.customScreenChance;
        releaseValue = reinterpret_cast<se::ReleaseValue>(
            reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + game.releaseManaged);
        if (tips.load(options.tooltipFile))
            log("Tooltips.xml: %u tip slots, %u ignored, %u invalid image layouts, %u invalid GIF speeds.",
                tips.configured, tips.ignored, tips.invalidLayouts,tips.invalidSpeeds);
        else log("Tooltips.xml missing or invalid. Keeping game text.");
        files = findImages(options.folder,options.output);
        const bool available = editor.connect(GetModuleHandleW(L"SKSEMenuFramework.dll"));
        if (files.empty() && !available) { log("No PNG/GIF in slots 001..1000. Original loading menu retained."); return false; }
        if (!background.initialize(swap, options.output, upscaler)) {
            log("D3D11 initialization failed.");
            return false;
        }
        auto size = background.internal;
        if (background.uiCopy) log("UI-copy: WIC output, single color target, no proxy fallback.");
        else if (!background.canScale) log("Direct-copy mode. Scaling via WIC.");
        log("Swap chain %ux%u format %u. Image %ux%u. Candidates: %zu",
            size.width, size.height, unsigned(size.format), background.source.width,
            background.source.height, files.size());
        return use(choose(background.source, {})) || available;
    }

    // Only this thread consumes edits. Discard old prefetch pixels because
    // the CPU fallback can already have baked the previous margins into them.
    void applyEdits() {
        if (state.load() == Prefetch::busy) return;
        auto library = edits.exchange(nullptr);
        if (!library) return;
        pending = {};
        state.store(Prefetch::idle);
        tips = std::move(library->tips);
        files = std::move(library->files);
        current.clear();
        gifStart = {};
        log("Editor settings applied. Candidates: %zu", files.size());
    }

    // Decide once per eligible menu. Native loads must not consume a prepared
    // image, advance a GIF, alter the current render target or draw a tooltip.
    bool useCustomScreen(uint64_t id) {
        if (lastChoice == id) return customScreen;
        editor.ini.apply(rendering,customScreenChance);
        lastChoice = id;
        selectedTip = nullptr;
        lastResult = Result::idle;
        lastFader = Fader::unknown;
        customScreen = true;
        if (rendering == Rendering::random) {
            const int roll = std::uniform_int_distribution<int>(1, 100)(screenRandom);
            customScreen = roll <= customScreenChance;
            log("Screen: %s (custom chance=%d%%, roll=%d)",
                customScreen ? "custom" : "game", customScreenChance, roll);
        }
        return customScreen;
    }

    void syncTip(void* menu, uint64_t id, const char* tip) {
        const auto result = text.sync(menu, releaseValue, invokeValue, id, tip);
        if (result == Result::method || result == Result::field) ++writes;
        if (result == Result::retained || result == Result::method || result == Result::field) {
            ++verified;
            const auto fader = text.inspect(menu, releaseValue);
            if (lastFader != fader) {
                lastFader = fader;
                log("Native hint fader: %s", fader == Fader::hidden ? "hidden" :
                    fader == Fader::transparent ? "zero alpha" : fader == Fader::active ? "positive alpha" : "unknown");
            }
        }
        if (result == lastResult) return;
        lastResult = result;
        switch (result) {
        case Result::waiting: log("Native hint field not ready. Retrying."); break;
        case Result::method: log("SetLoadingText: matching readback."); break;
        case Result::field: log("Direct native field: matching readback."); break;
        case Result::retained: log("Native text retained. Visibility controlled by menu."); break;
        case Result::restored: log("Restored native hint on reused menu."); break;
        case Result::failed: log("Native text readback mismatch. Retrying."); break;
        default: break;
        }
    }

    bool gpuReady(HRESULT status) {
        if (FAILED(gpuFailure)) return false;
        if (FAILED(status)) {
            gpuFailure = status;
            animation.stop();
            log("Graphics failure 0x%08X. Custom rendering stopped until restart.", unsigned(status));
            return false;
        }
        if (status == S_OK) return true;
        if (!gpuBusy.fetch_add(1)) log("GPU copies still pending. Skipping custom work without waiting.");
        return false;
    }

    bool currentMenu(uint64_t id) const {
        return inSession.load() && open.load() && sequence.load() == id;
    }

    void display(void* menu) noexcept {
        const auto id = sequence.load();
        if (!currentMenu(id) || renderingFrame.test_and_set()) return;
        struct ReleaseFrame {
            std::atomic_flag& flag;
            ~ReleaseFrame() { flag.clear(); }
        } release{renderingFrame};
        try {
            if (!currentMenu(id) || FAILED(gpuFailure)) return;
            if (!useCustomScreen(id)) { syncTip(menu, id, nullptr); return; }
            if (!gpuReady(background.frameStatus()) || !currentMenu(id)) return;
            const bool first = id != lastDraw;
            if (first) {
                bool changed = false;
                applyEdits();
                if (current.empty()) {
                    if (files.empty() || !use(choose(background.source, {}))) {
                        customScreen = false;
                        syncTip(menu,id,nullptr);
                        return;
                    }
                    changed = true;
                } else if (lastDraw && state.load() == Prefetch::ready) {
                    changed = use(std::move(pending));
                    pending = {};
                    state.store(Prefetch::idle);
                }
                if (gifStart.delayMs) {
                    log("GIF %s speed=%d%%",current.filename().u8string().c_str(),gifSpeed);
                    if (lastDraw && !changed) background.update(gifStart);
                    if (!animation.start(gifStart, background.source, background.canScale, GetTickCount64(), layout))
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
                auto next = animation.poll(GetTickCount64(),gifSpeed);
                if (!next.pixels.empty()) background.update(next);
            }
            if (!currentMenu(id)) {
                animation.stop();
                return;
            }
            auto surface = background.destination();
            // Menu events can arrive while inspecting the upscaler's attachments.
            if (!currentMenu(id)) return;
            const bool painted = background.paint(surface, layout);
            if (painted && background.uiCopy) background.markSubmitted();
            if (!currentMenu(id) || !gpuReady(background.device->GetDeviceRemovedReason())) return;
            if (background.uiCopy) {
                if (!painted) ++skippedUi;
                if (first) observedChanges = 0;
                const auto& o = background.observed;
                if (observedChanges < 6 && (first || o != lastObserved)) {
                    log("UI-copy %s: %ux%u fmt=%u bind=0x%x misc=0x%x colors=%u depth=%d viewport=%d",
                        painted ? "accepted" : "skipped", o.width, o.height, o.format, o.bind, o.misc,
                        o.targets, int(o.depth), int(o.fullscreen));
                    lastObserved = o;
                    ++observedChanges;
                }
            }
            if (painted) ++frames;
            syncTip(menu, id, painted ? selectedTip : nullptr);
            if (first || (painted && previous != surface.size)) {
                if (background.canScale) {
                    const auto p = layout.place(surface.size, background.content.width, background.content.height);
                    log("Image fit=%s, rectangle x=%u y=%u %ux%u", layout.fit ? "ON" : "OFF",
                        p.x, p.y, p.width, p.height);
                }
                previous = surface.size;
                log("%s %s before UI. Target %ux%u format %u (%s), menu event %s",
                    painted ? "Drew" : "Failed to draw", current.filename().u8string().c_str(),
                    previous.width, previous.height, unsigned(previous.format),
                    surface.bound ? "bound" : background.uiCopy ? "no UI target" : "swap chain",
                    open.load() ? "received" : "pending");
            }
            if (first && currentMenu(id)) prefetch();
        } catch (...) { log("Background unavailable. Drawing original loading UI."); }
    }
};

// SKSE keeps the DLL, event sink and hook for the entire game process.
std::atomic<Player*> active{};
void onDisplay(void* menu) {
    if (auto player = active.load()) player->display(menu);
    displayOriginal.load()(menu);
}

bool activate(IDXGISwapChain* chain, const Options& options, void* dispatcher,
              se::Register subscribe, se::Screens* screens, void** menuTable, const se::Addresses& game,
              bool upscaler) {
    if (!options.enabled || !chain || !dispatcher || !subscribe || active.load()) return false;
    auto player = std::make_unique<Player>();
    if (!player->initialize(chain, options, game, upscaler)) return false;
    auto original = reinterpret_cast<Display>(menuTable[6]);
    if (!install(menuTable + 6, original, onDisplay, displayOriginal)) return false;
    auto instance = player.release();
    active.store(instance);
    subscribe(dispatcher, instance);
    if (instance->editor.connected) {
        instance->editor.install(options,instance->background.device.Get(),instance->edits,instance->background.source);
        log("SKSE Menu Framework: INI and XML editors registered.");
    } else log("SKSE Menu Framework absent or incompatible. Editor disabled.");
    log("LoadingMenu hook installed. Native UI enabled. No Present or ResizeBuffers hook.");
    if (instance->files.empty()) log("No usable images. Waiting for a rescan. Original models retained.");
    else if (options.rendering == Rendering::minimize) {
        const auto removed = se::suppressModels(screens);
        instance->modelsSuppressed = removed > 0;
        log("Minimize ON. Loading NIFs removed: %u",removed);
    } else if (options.rendering == Rendering::random)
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
    if (msg->type != se::dataLoaded || !runtimeInfo) return;
    try {
        startLog();
        wchar_t exe[32768]{};
        const DWORD len = GetModuleFileNameW(nullptr, exe, 32768);
        if (!len || len >= 32768) return;
        auto options = readOptions(fs::path(exe).parent_path() / L"Data");
        log("Folder: %s", options.folder.u8string().c_str());
        const bool upscaler = GetModuleHandleW(L"SkyrimUpscaler.dll") != nullptr;
        log("Detected: SSEDisplayTweaks=%d SkyrimUpscaler=%d LoadingMenuOverhaul=%d",
            GetModuleHandleW(L"SSEDisplayTweaks.dll") != nullptr,
            upscaler,
            GetModuleHandleW(L"LoadingMenuOverhaul.dll") != nullptr);
        const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto& game = *runtimeInfo;
        auto table = se::loadingMenuTable(base,game);
        if (!table) {
            log("Unexpected LoadingMenu vtable. Inactive.");
            return;
        }
        auto swap = *reinterpret_cast<IDXGISwapChain**>(base + game.renderer + 0x70);
        if (!options.enabled) {
            // Leave the render hook, event dispatcher and model records untouched.
            // Framework callbacks and preview workers have process lifetime.
            static auto* disabledEditor = new Editor();
            static auto* unused = new Updates();
            ComPtr<ID3D11Device> device;
            if (!Editor::instance && disabledEditor->connect(GetModuleHandleW(L"SKSEMenuFramework.dll"))) {
                if (swap) swap->GetDevice(IID_PPV_ARGS(&device));
                auto size = windowSize(swap);
                ComPtr<ID3D11Texture2D> buffer;
                if (swap && SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(&buffer))))
                    size = outputSize(describe(buffer.Get()),upscaler,options.output,size);
                disabledEditor->install(options, device.Get(), *unused,size);
            }
            log("Disabled. No loading hook installed.");
            return;
        }
        auto manager = *reinterpret_cast<std::byte**>(base + game.menuManager);
        auto data = *reinterpret_cast<std::byte**>(base + game.dataHandler);
        auto screens = data ? reinterpret_cast<se::Screens*>(data + 0x10 + 81 * sizeof(se::Screens)) : nullptr;
        bool ok = activate(swap, options, manager ? manager + 8 : nullptr,
                           reinterpret_cast<se::Register>(base + game.addSink), screens, table, game, upscaler);
        log(ok ? "Active." : "Inactive. Check folder, PNG format and renderer.");
    } catch (const std::exception& ex) { log("Initialization error: %s", ex.what()); }
      catch (...) { log("Initialization error."); }
}
}
}

// AE checks this data export before calling Load. SE still uses Query.
extern "C" __declspec(dllexport) constinit const se::VersionData SKSEPlugin_Version{
    1, se::pluginVersion, "PNGLoadingScreen", "", "", 0, 0, {se::runtime, se::aeRuntime}, 0
};

extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const se::Interface* skse, se::PluginInfo* info) {
    if (!skse || !info) return false;
    *info = {1, "PNGLoadingScreen", se::pluginVersion};
    return !skse->isEditor && se::addresses(skse->game);
}

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const se::Interface* skse) {
    if (!skse || skse->isEditor || !se::addresses(skse->game) || !skse->query || !skse->handle) return false;
    png::runtimeInfo = se::addresses(skse->game);
    auto bus = static_cast<se::Messaging*>(skse->query(se::messagingID));
    return bus && bus->version >= 1 && bus->listen &&
           bus->listen(skse->handle(), "SKSE", png::message);
}
