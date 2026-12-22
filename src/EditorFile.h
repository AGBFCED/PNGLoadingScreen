#pragma once
#include "Tooltips.h"
#include <atomic>
#include <fstream>
#include <stdexcept>
#include <optional>

namespace png {
struct Library {
    Tooltips tips;
    std::vector<fs::path> files;
};

// Editor updates are consumed at a menu boundary, never while the loader
// holds a pointer into the current XML or the prefetch worker is choosing.
using Updates = std::atomic<std::shared_ptr<Library>>;

struct SettingsFile {
    fs::path path;
    std::optional<std::string> original;
    enum class Save { ok, conflict, invalid, io };
    static std::optional<std::string> read(const fs::path& file, size_t limit = 1024 * 1024) {
        if (!fs::exists(file)) return {};
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        auto size = in.tellg();
        if (!in || size < 0 || size > std::streamoff(limit)) throw std::runtime_error("Settings file read");
        std::string bytes(size_t(size), '\0');
        if (!in.seekg(0).read(bytes.data(), size)) throw std::runtime_error("Settings file read");
        return bytes;
    }


    Save commit(std::string bytes, size_t limit = 1024 * 1024) noexcept {
        if (bytes.empty() || bytes.size() > limit) return Save::invalid;
        try {
            if (read(path,limit) != original) return Save::conflict;
            fs::create_directories(path.parent_path());
            // Create a unique sibling without truncating a pre-existing file.
            auto tmp = path;
            tmp += L".tmp." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
            auto h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE) return Save::io;
            struct Temp {
                fs::path& file;
                bool active = true;
                ~Temp() { if (active) DeleteFileW(file.c_str()); }
            } cleanup{tmp};
            DWORD written = 0;
            bool good = WriteFile(h, bytes.data(), DWORD(bytes.size()), &written, nullptr) &&
                        written == bytes.size() && FlushFileBuffers(h);
            CloseHandle(h);
            if (!good || read(tmp,limit) != bytes) return Save::io;
            if (read(path,limit) != original) return Save::conflict;
            if (original) {
                auto backup = path;
                backup += L".bak";
                if (!CopyFileW(path.c_str(), backup.c_str(), FALSE) || read(backup,limit) != original) return Save::io;
            }
            if (read(path,limit) != original) return Save::conflict;
            DWORD flags = MOVEFILE_WRITE_THROUGH | (original ? MOVEFILE_REPLACE_EXISTING : 0);
            if (!MoveFileExW(tmp.c_str(), path.c_str(), flags)) return Save::io;
            cleanup.active = false;
            if (read(path,limit) != bytes) return Save::io;
            original = std::move(bytes);
            return Save::ok;
        } catch (...) { return Save::io; }
    }
};

struct EditorFile : SettingsFile {
    Tooltips tips;
    bool writable = false;

    bool open(const fs::path& file) {
        writable = false;
        path = file;
        original = read(path,Tooltips::maxBytes);
        tips = {};
        if (original && (!tips.readXml(*original) || original->find('\0') != std::string::npos ||
                         tips.duplicates || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                         original->data(), int(original->size()), nullptr, 0))) return false;
        writable = true;
        return true;
    }

    static std::string encode(int id, const Tooltips::Entry& entry) {
        static constexpr const char* names[]{"top-left","top","top-right","left","center","right",
                                              "bottom-left","bottom","bottom-right"};
        const auto& p = entry.layout;
        if (id < 1 || id > maxSlot || p.position >= 9 || entry.chance < 0 || entry.chance > 100)
            throw std::runtime_error("Invalid setting");
        std::string tag = "<Image id=\"" + slotName(id) + "\"";
        auto attr = [&](const char* key, const std::string& value) {
            tag += " " + std::string(key) + "=\"" + value + "\"";
        };
        if (!entry.inherited) attr("chance", std::to_string(entry.chance));
        if (entry.speed != 100) attr("speed",std::to_string(entry.speed));
        attr("fit", p.fit ? "ON" : "OFF");
        attr("scale",std::to_string(p.percent));
        attr("position", names[p.position]);
        attr("marginLeft",std::to_string(p.left));
        attr("marginTop",std::to_string(p.top));
        attr("marginRight",std::to_string(p.right));
        attr("marginBottom",std::to_string(p.bottom));
        if (entry.lines.empty()) return tag + "/>";
        tag += ">";
        for (const auto& line : entry.lines) {
            tag += "\r\n    <Tip>";
            for (char c : line) {
                if (c == '&') tag += "&amp;";
                else if (c == '<') tag += "&lt;";
                else if (c == '>') tag += "&gt;";
                else tag += c;
            }
            tag += "</Tip>";
        }
        return tag + "\r\n  </Image>";
    }

    // XmlLite has already validated the structure, IDs and DTD prohibition.
    // Locate just the selected element by ordinal so other entries, comments,
    // whitespace, CDATA and the BOM stay byte-for-byte intact.
    static std::string patch(std::string xml, unsigned ordinal, const std::string& replacement) {
        size_t cursor = 0, start = std::string::npos;
        unsigned index = 0;
        while ((cursor = xml.find('<', cursor)) != xml.npos) {
            const auto token = std::string_view(xml).substr(cursor);
            auto skip = [&](const char* terminator) {
                auto end = xml.find(terminator, cursor + 2);
                if (end == xml.npos) throw std::runtime_error("XML boundary");
                cursor = end + std::char_traits<char>::length(terminator);
            };
            if (token.starts_with("<!--")) { skip("-->"); continue; }
            if (token.starts_with("<![CDATA[")) { skip("]]>"); continue; }
            if (token.starts_with("<?")) { skip("?>"); continue; }
            auto end = cursor + 1;
            for (; end < xml.size() && xml[end] != '>'; ++end) {
                if (xml[end] == '\'' || xml[end] == '"') {
                    end = xml.find(xml[end],end+1);
                    if (end == xml.npos) throw std::runtime_error("XML attribute");
                }
            }
            if (end == xml.size()) break;
            bool empty = xml[end-1] == '/';
            if (token.starts_with("<Image") && ++index == ordinal) start = cursor;
            if (start != xml.npos && (token.starts_with("</Image") || (cursor == start && empty)))
                return xml.replace(start, end+1-start, replacement);
            if (!ordinal && token.starts_with("</Tooltips"))
                return xml.insert(cursor, "  " + replacement + "\r\n");
            if (!ordinal && empty && token.starts_with("<Tooltips"))
                return xml.replace(end-1, 2, ">\r\n  " + replacement + "\r\n</Tooltips>");
            cursor = end + 1;
        }
        throw std::runtime_error("XML slot");
    }

    Save save(int id, const Tooltips::Entry& entry) noexcept {
        if (!writable || id < 1 || id > maxSlot) return Save::invalid;
        try {
            auto bytes = patch(original.value_or("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<Tooltips/>\r\n"),
                               tips.entries[id].ordinal, encode(id, entry));
            Tooltips checked;
            if (!checked.readXml(bytes) || checked.duplicates) return Save::invalid;
            auto& stored = checked.entries[id];
            if (!stored.defined || stored.lines != entry.lines || stored.layout != entry.layout || stored.speed != entry.speed ||
                stored.chance != (entry.inherited ? checked.defaultChance : entry.chance)) return Save::invalid;
            auto result = commit(std::move(bytes),Tooltips::maxBytes);
            if (result != Save::ok) return result;
            tips = std::move(checked);
            return Save::ok;
        } catch (...) { return Save::io; }
    }
};
}
