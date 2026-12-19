#pragma once
#include "Skyrim.h"
#include <Windows.h>
#include <string>
#include <utility>
#include <algorithm>

namespace se {
// SKSE64 2.0.20 ScaleformValue.h. Managed values never leave a render call.
struct MovieValue {
    void* owner{};
    u32 type{};
    u32 pad{};
    union {
        void* object{};
        const char* string;
        const char** managed;
        const wchar_t* wide;
        const wchar_t** managedWide;
        double number;
        bool boolean;
    };
};
static_assert(sizeof(MovieValue) == 0x18 && offsetof(MovieValue, object) == 0x10);
using ReleaseValue = void (*)(void*, MovieValue*, void*);
using InvokeValue = bool (*)(void*, void*, MovieValue*, const char*, MovieValue*, u32, bool);
using GetVariable = bool (*)(void*, MovieValue*, const char*);
using SetVariable = void (*)(void*, const char*, MovieValue*, u32);

class LoadingText {
    static constexpr const char* fields[] = {
        "_root.Menu_mc.LoadingTextFader.LoadingText.textField.text",
        "_root.Menu_mc.LoadingText.text",
        "_root.Menu_mc.LoadingTextFader.LoadingText.text",
        "_root.Menu_mc.LoadingText.textField.text"
    };
    struct Local {
        ReleaseValue release;
        MovieValue value{};
        ~Local() {
            if ((value.type & 0x40) && value.owner) release(value.owner, &value, value.object);
        }
    };
    struct Movie {
        void* view;
        GetVariable get;
        SetVariable set;
        ReleaseValue release;
        InvokeValue invoke;

        bool read(const char* path, std::string& out) const {
            Local item{release};
            auto& v = item.value;
            if (!get(view, &v, path)) return false;
            const bool owned = (v.type & 0x40) != 0;
            if ((v.type & 0x8f) == 4) {
                auto str = owned && v.managed ? *v.managed : v.string;
                if (!str) return false;
                out = str;
            } else if ((v.type & 0x8f) == 5) {
                auto str = owned && v.managedWide ? *v.managedWide : v.wide;
                if (!str) return false;
                int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, str, -1, nullptr, 0, nullptr, nullptr);
                if (!count) return false;
                out.resize(count);
                if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, str, -1, out.data(), count, nullptr, nullptr))
                    return false;
                out.pop_back();
            } else return false;
            std::replace(out.begin(), out.end(), '\r', '\n');
            return true;
        }

        // Both the vanilla and Nordic menus implement this method. It uses
        // their own SetText, formatting and visibility logic. Never restart
        // refreshLoadingText, which requests a new game hint and animation.
        bool native(MovieValue& argument) const {
            Local menu{release};
            auto& v = menu.value;
            if (!invoke || !get(view, &v, "_root.Menu_mc") || !v.owner || !v.object ||
                (v.type & 0x8f) != 8) return false;
            return invoke(v.owner, v.object, nullptr, "SetLoadingText", &argument, 1, true);
        }

        bool write(const char* path, const char* text, bool& method) const {
            MovieValue arg;
            arg.type = 4;
            arg.string = text;
            std::string actual;
            method = native(arg);
            if (method && read(path, actual) && actual == text) return true;
            if (!set) return false;
            method = false;
            set(view, path, &arg, 0);
            return read(path, actual) && actual == text;
        }
    };

    // Keep only copied strings and an identity token. Access an old field
    // exclusively through a freshly supplied live view, never a saved pointer.
    struct Change {
        uintptr_t identity{};
        uint64_t sequence{};
        const char* path{};
        std::string before, tip;
    } change;

public:
    enum class Result { waiting, method, field, retained, restored, idle, failed };
    enum class Fader { unknown, hidden, transparent, active };
    // Diagnostic only. Do not set _visible, _alpha, or advance the timeline.
    static Fader inspect(void* menu, ReleaseValue release) {
        if (!menu || !release) return Fader::unknown;
        auto view = *reinterpret_cast<void**>(static_cast<std::byte*>(menu) + 0x10);
        if (!view) return Fader::unknown;
        auto get = reinterpret_cast<GetVariable>((*reinterpret_cast<void***>(view))[0x11]);
        Local visible{release}, alpha{release};
        if (!get || !get(view, &visible.value, "_root.Menu_mc.LoadingTextFader._visible") ||
            visible.value.type != 2) return Fader::unknown;
        if (!visible.value.boolean) return Fader::hidden;
        if (!get(view, &alpha.value, "_root.Menu_mc.LoadingTextFader._alpha") ||
            alpha.value.type != 3) return Fader::unknown;
        return alpha.value.number > 0 ? Fader::active : Fader::transparent;
    }
    Result sync(void* menu, ReleaseValue release, InvokeValue invoke, uint64_t id, const char* tip) {
        if (!tip && !change.path) return Result::idle;
        if (!menu || !release) return Result::waiting;
        auto view = *reinterpret_cast<void**>(static_cast<std::byte*>(menu) + 0x10);
        if (!view) return Result::waiting;
        auto table = *reinterpret_cast<void***>(view);
        Movie movie{view, reinterpret_cast<GetVariable>(table[0x11]),
                    reinterpret_cast<SetVariable>(table[0x10]), release, invoke};
        if (!movie.get) return Result::waiting;
        auto identity = reinterpret_cast<uintptr_t>(view);
        if (change.identity != identity) change = {};
        std::string current;
        bool method = false;
        if (change.path) {
            if (movie.read(change.path, current)) {
                if (current == change.tip) {
                    if (tip && change.sequence == id && change.tip == tip) return Result::retained;
                    // A reused movie may still contain our last tip. Never
                    // overwrite a newer game hint when switching to native.
                    if (!movie.write(change.path, change.before.c_str(), method)) return Result::failed;
                    change = {};
                    if (!tip) return Result::restored;
                } else change = {};
            } else if (!tip) return Result::waiting;
        }
        if (!tip) return Result::idle;
        for (auto path : fields) {
            if (!movie.read(path, current)) continue;
            if (current == tip) return Result::retained;
            Change next{identity, id, path, std::move(current), tip};
            if (!movie.write(path, tip, method)) return Result::failed;
            change = std::move(next);
            return method ? Result::method : Result::field;
        }
        return Result::waiting;
    }
};
}
