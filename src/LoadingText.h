#pragma once
#include "Skyrim.h"

namespace se {
// GFxValue / GFxMovieView in SKSE64 2.0.20. Never retain a movie or managed
// Scaleform value beyond one LoadingMenu::PostDisplay call.
struct MovieValue {
    void* owner{};
    u32 type{};
    u32 pad{};
    union {
        void* object{};
        const char* string;
    };
    bool isString() const { return (type & 0x8f) == 4 || (type & 0x8f) == 5; }
};
static_assert(sizeof(MovieValue) == 0x18 && offsetof(MovieValue, object) == 0x10);
using ReleaseValue = void (*)(void*, MovieValue*, void*);
using GetVariable = bool (*)(void*, MovieValue*, const char*);
using SetVariable = bool (*)(void*, const char*, const MovieValue*, u32);

class LoadingText {
    struct Field { const char* text; const char* html; };
    static constexpr Field fields[] = {
        {"_root.Menu_mc.LoadingTextFader.LoadingText.textField.text",
         "_root.Menu_mc.LoadingTextFader.LoadingText.textField.htmlText"},
        {"_root.Menu_mc.LoadingText.text", "_root.Menu_mc.LoadingText.htmlText"},
        {"_root.Menu_mc.LoadingTextFader.LoadingText.text",
         "_root.Menu_mc.LoadingTextFader.LoadingText.htmlText"}
    };

    void* view{};
    MovieValue old{};
    const char* restore{};
    SetVariable set{};
    ReleaseValue release{};

    void clear() noexcept {
        if ((old.type & 0x40) && old.owner) release(old.owner, &old, old.object);
        old = {};
    }

public:
    explicit LoadingText(ReleaseValue fn) : release(fn) {}
    LoadingText(const LoadingText&) = delete;
    LoadingText& operator=(const LoadingText&) = delete;

    bool show(void* menu, const char* text) noexcept {
        if (!text || !menu || !release) return false;
        view = *reinterpret_cast<void**>(static_cast<std::byte*>(menu) + 0x10);
        if (!view) return false;
        auto vtable = *reinterpret_cast<void***>(view);
        set = reinterpret_cast<SetVariable>(vtable[0x10]);
        auto get = reinterpret_cast<GetVariable>(vtable[0x11]);
        if (!set || !get) return false;
        MovieValue replacement;
        replacement.type = 4; // unmanaged UTF-8 string owned by Tooltips
        replacement.string = text;
        for (const auto& field : fields) {
            // Save the original formatting where available. Always submit the
            // user's text as plain text, never as HTML or an ActionScript call.
            for (const auto* path : {field.html, field.text}) {
                if (get(view, &old, path) && old.isString() &&
                    set(view, field.text, &replacement, 0)) {
                    restore = path;
                    return true;
                }
                clear();
            }
        }
        return false;
    }

    ~LoadingText() {
        if (restore) set(view, restore, &old, 0);
        clear();
    }
};
}
