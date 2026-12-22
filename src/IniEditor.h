#pragma once
#include "EditorFile.h"
#include <algorithm>
#include <string_view>

namespace png {
struct IniEditor : SettingsFile {
    Options draft;
    std::vector<char> directory;
    bool loaded = false, dirty = false;
    const char* status = "";
    // -1 = no change. One value keeps chance and mode consistent at the menu boundary.
    std::atomic<int> nextMode{-1};

    static std::string_view trim(std::string_view s) {
        auto begin = s.find_first_not_of(" \t\r");
        if (begin == s.npos) return {};
        return s.substr(begin,s.find_last_not_of(" \t\r") - begin + 1);
    }
    static bool equal(std::string_view a, std::string_view b) {
        return a.size() == b.size() && !_strnicmp(a.data(),b.data(),a.size());
    }
    static std::string utf8(const fs::path& folder) {
        auto bytes = folder.u8string();
        return std::string(bytes.begin(),bytes.end());
    }
    static bool valid(const std::string& folder) {
        return !trim(folder).empty() && folder.size() < 32768 &&
            folder.find_first_of("\r\n\"<>|*?") == folder.npos &&
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,folder.data(),int(folder.size()),nullptr,0)>0;
    }
    void open(const fs::path& ini) noexcept {
        try {
            path = ini;
            auto bytes = read(path);
            if (bytes && !bytes->empty() && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,
                            bytes->data(),int(bytes->size()),nullptr,0)) throw std::runtime_error("Not UTF-8");
            auto settings = parseIni(bytes.value_or(""));
            auto name = utf8(settings.folder);
            if (!valid(name)) throw std::runtime_error("Invalid folder");
            std::vector<char> buf(32768,0);
            std::copy(name.begin(),name.end(),buf.begin());
            directory = std::move(buf);
            draft = std::move(settings);
            original = std::move(bytes);
            loaded = true;
            dirty = false;
            status = "";
        } catch (...) { status = "INI를 읽지 못했습니다. UTF-8 형식과 설정값을 확인하세요."; }
    }

    // Preserve unknown keys, comments, BOM and unrelated sections. Rewrite
    // every occurrence of a known key so duplicate sections cannot override it.
    std::string updated(const std::string& folder) const {
        struct Key { const char* name; std::string value; bool seen = false; };
        Key keys[]{
            {"Enabled",draft.enabled ? "ON" : "OFF"},
            {"MinimizeRendering",draft.rendering == Rendering::random ? "RANDOM" :
                                 draft.rendering == Rendering::minimize ? "ON" : "OFF"},
            {"CustomScreenChance",std::to_string(draft.customScreenChance)},
            {"Resolution",draft.output == Output::automatic ? "AUTO" : draft.output == Output::qhd ? "QHD" : "FHD"},
            {"ImageDirectory","\"" + folder + "\""}
        };
        std::string_view raw = original ? std::string_view(*original) : std::string_view{};
        std::string out;
        if (raw.starts_with("\xef\xbb\xbf")) { out += "\xef\xbb\xbf"; raw.remove_prefix(3); }
        const char* eol = raw.find("\r\n") == raw.npos ? "\n" : "\r\n";
        bool general = false;
        size_t insertion = std::string::npos;
        while (!raw.empty()) {
            auto end = raw.find('\n');
            auto line = raw.substr(0,end == raw.npos ? raw.size() : end+1);
            raw.remove_prefix(line.size());
            auto body = line.substr(0,line.find_first_of("\r\n"));
            auto clean = trim(body);
            if (clean.starts_with('[')) general = equal(clean,"[General]");
            auto eq = body.find('=');
            bool written = false;
            if (general && eq != body.npos) {
                for (auto& key : keys) if (equal(trim(body.substr(0,eq)),key.name)) {
                    out += body.substr(0,eq+1);
                    out += key.value;
                    out += line.substr(body.size());
                    key.seen = written = true;
                    break;
                }
            }
            if (!written) out += line;
            if (general) insertion = out.size();
        }
        if (insertion == out.npos) {
            if (!out.empty() && out != "\xef\xbb\xbf" && out.back() != '\n') out += eol;
            out += "[General]";
            out += eol;
            insertion = out.size();
        }
        std::string missing;
        for (auto& key : keys) if (!key.seen) missing += std::string(key.name) + "=" + key.value + eol;
        if (!missing.empty() && insertion && out[insertion-1] != '\n') missing.insert(0,eol);
        out.insert(insertion,missing);
        return out;
    }
    void save(const Options& startup) noexcept {
        if (!loaded || directory.empty()) return;
        try {
            std::string folder(directory.data());
            if (!valid(folder)) { status = "이미지 폴더 경로를 확인하세요."; return; }
            auto bytes = updated(folder);
            auto check = parseIni(bytes);
            if (check.enabled != draft.enabled || check.output != draft.output ||
                check.rendering != draft.rendering || check.customScreenChance != draft.customScreenChance ||
                utf8(check.folder) != folder) {
                status = "INI 검증에 실패했습니다. 원본을 유지합니다.";
                return;
            }
            auto result = commit(std::move(bytes));
            if (result == Save::conflict) { status = "외부 수정이 감지되었습니다. 다시 읽기 후 수정하세요."; return; }
            if (result != Save::ok) { status = "INI 저장 실패. 파일 경로와 권한을 확인하세요."; return; }
            draft.folder = check.folder;
            dirty = false;
            bool sameModelMode = (startup.rendering == Rendering::minimize) ==
                                 (draft.rendering == Rendering::minimize);
            auto data = path.parent_path().parent_path().parent_path();
            bool live = startup.enabled && draft.enabled && sameModelMode && draft.output == startup.output &&
                        (data / draft.folder).lexically_normal() == startup.folder;
            // When a restart-only change is pending keep the current session coherent.
            nextMode.store(live ? (draft.rendering == Rendering::random ? 101 : 0) + draft.customScreenChance : -1);
            status = live ? "INI 저장 완료. 다음 로딩부터 적용됩니다." : "INI 저장 완료. 게임 재시작 후 적용됩니다.";
        } catch (...) { status = "INI를 저장하지 못했습니다. 설정값을 확인하세요."; }
    }
    void apply(Rendering& mode, int& chance) {
        int pending = nextMode.exchange(-1);
        if (pending < 0) return;
        if (mode != Rendering::minimize) mode = pending >= 101 ? Rendering::random : Rendering::full;
        chance = pending % 101;
    }
    void change() { dirty = true; status = "저장하지 않은 변경 사항이 있습니다."; }

    template<class API>
    void page(const API& ui, const Options& startup) {
        if (!loaded) open(startup.iniFile);
        ui.label("PNGLoadingScreen.ini");
        if (!loaded) { ui.label(status); return; }
        if (ui.checkbox("모드 활성화",&draft.enabled)) change();
        int mode = static_cast<int>(draft.rendering);
        if (ui.combo("로딩 방식",&mode,"ON  모델 최소화\0OFF  모델 유지\0RANDOM  무작위\0",3)) {
            draft.rendering = static_cast<Rendering>(mode);
            change();
        }
        ui.label(mode == 2 ? "게임 화면과 커스텀 화면을 로딩마다 선택합니다." :
                             mode == 0 ? "3D 모델을 끕니다. 배경을 그리지 못하면 UI만 보일 수 있습니다." :
                             "커스텀 배경을 표시하고 기존 3D 모델 처리도 유지합니다.");
        ui.disable(mode != 2);
        if (ui.slider("커스텀 화면 확률",&draft.customScreenChance,0,100,"%d%%",0)) {
            draft.customScreenChance = std::clamp(draft.customScreenChance,0,100);
            change();
        }
        ui.enable();
        ui.label("이미지별 툴팁 확률은 XML 이미지 편집에서 조절합니다.");
        ui.separator();
        int resolution = static_cast<int>(draft.output);
        if (ui.combo("업스케일러 출력 보정",&resolution,"자동 (권장)\0QHD  2560 x 1440\0FHD  1920 x 1080\0",3)) {
            draft.output = static_cast<Output>(resolution);
            change();
        }
        ui.label("이미지 폴더   (Data 기준 또는 절대 경로)");
        ui.width(-1);
        if (ui.inputText("##directory",directory.data(),directory.size(),0,nullptr,nullptr)) change();
        ui.label("해상도와 관계없이 이 폴더에 001.png ~ 1000.gif를 넣으세요.");
        ui.separator();
        ui.label("OFF와 RANDOM 간 전환 및 화면 확률은 다음 로딩부터 적용됩니다. 모드 활성화, ON 모드 전환 및 해제, 해상도나 경로 변경은 게임 재시작이 필요합니다.");
        ui.disable(!dirty);
        if (ui.button("INI 저장",{})) save(startup);
        ui.enable();
        ui.next();
        if (ui.button("변경 취소 / 다시 읽기",{})) open(startup.iniFile);
        if (*status) ui.label(status);
    }
};
}
