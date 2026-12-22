#include "Tooltips.h"
#include <shlwapi.h>
#include <xmllite.h>
#include <fstream>
#include <string_view>

namespace png {
namespace {
int parsePercent(std::wstring_view value, int limit = 100) {
    if (value.empty() || value.size() > 3) return -1;
    int n = 0;
    for (wchar_t c : value) {
        if (c < L'0' || c > L'9') return -1;
        n = n * 10 + (c - L'0');
    }
    return n <= limit ? n : -1;
}

std::wstring attribute(IXmlReader* reader, const wchar_t* name, std::wstring fallback = {}) {
    if (reader->MoveToAttributeByName(name, nullptr) != S_OK) return fallback;
    const wchar_t* value{};
    if (FAILED(reader->GetValue(&value, nullptr))) return {};
    std::wstring result(value);
    reader->MoveToElement();
    return result;
}

bool readLayout(IXmlReader* reader, GifLayout& layout) {
    const auto fit = attribute(reader, L"fit", L"ON");
    if (!_wcsicmp(fit.c_str(), L"OFF")) layout.fit = false;
    else if (_wcsicmp(fit.c_str(), L"ON")) return false;
    const auto pos = attribute(reader, L"position", L"center");
    constexpr const wchar_t* names[] = {
        L"top-left", L"top", L"top-right", L"left", L"center", L"right",
        L"bottom-left", L"bottom", L"bottom-right"
    };
    for (layout.position = 0; layout.position < 9; ++layout.position)
        if (!_wcsicmp(names[layout.position], pos.c_str())) break;
    if (layout.position == 9) return false;
    auto margin = [&](const wchar_t* key, UINT& out, UINT fallback) {
        const auto val = attribute(reader, key, std::to_wstring(fallback));
        if (val.empty() || val.size() > 5) return false;
        out = 0;
        for (auto digit : val) {
            if (digit < L'0' || digit > L'9') return false;
            out = out * 10 + (digit - L'0');
        }
        return out <= 16384;
    };
    UINT all{};
    return margin(L"scale", layout.percent, 100) && layout.percent >= 1 && layout.percent <= 400 &&
           margin(L"margin", all, 0) && margin(L"marginLeft", layout.left, all) &&
           margin(L"marginTop", layout.top, all) && margin(L"marginRight", layout.right, all) &&
           margin(L"marginBottom", layout.bottom, all);
}

std::string textLine(std::wstring_view raw) {
    const auto start = raw.find_first_not_of(L" \t\n\r");
    if (start == raw.npos) return {};
    raw = raw.substr(start, raw.find_last_not_of(L" \t\n\r") - start + 1);
    std::string out(raw.size() * 4, '\0');
    int len = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, raw.data(), int(raw.size()),
                                  out.data(), int(out.size()), nullptr, nullptr);
    out.resize(len);
    return out;
}

bool parse(IXmlReader* r, Tooltips& result) {
    int defaultChance = 100;
    int slot = 0;
    unsigned ordinal = 0;
    bool root = false;
    std::wstring line;
    XmlNodeType type{};
    HRESULT hr;
    while ((hr = r->Read(&type)) == S_OK) {
        UINT depth = 0;
        if (FAILED(r->GetDepth(&depth))) return false;
        if (type == XmlNodeType_Element) {
            const wchar_t* name{};
            if (FAILED(r->GetQualifiedName(&name, nullptr))) return false;
            const std::wstring tag(name);
            const bool empty = r->IsEmptyElement() != FALSE;
            if (depth == 0 && tag == L"Tooltips") {
                root = true;
                defaultChance = parsePercent(attribute(r, L"chance", L"100"));
                if (defaultChance < 0) return false;
                result.defaultChance = defaultChance;
            } else if (depth == 1 && tag == L"Image") {
                ++ordinal;
                slot = 0;
                const auto id = attribute(r, L"id");
                int n = slotNumber(id);
                bool inherited = r->MoveToAttributeByName(L"chance", nullptr) != S_OK;
                if (!inherited) r->MoveToElement();
                int chance = parsePercent(attribute(r, L"chance", std::to_wstring(defaultChance)));
                if (n <= 0 || result.entries[n].defined) {
                    if (n > 0) result.duplicates = true;
                    ++result.ignored;
                    continue;
                }
                auto& entry = result.entries[n];
                entry.defined = true;
                entry.ordinal = ordinal;
                entry.inherited = inherited;
                const int speed = parsePercent(attribute(r,L"speed",L"100"),maxGifSpeed);
                if (speed < minGifSpeed) ++result.invalidSpeeds;
                else entry.speed = speed;
                if (!readLayout(r, entry.layout)) {
                    entry.layout = {};
                    ++result.invalidLayouts;
                }
                if (chance < 0) { ++result.ignored; continue; }
                result.entries[n].chance = chance;
                if (empty) continue;
                slot = n;
            } else if (depth == 2 && tag == L"Tip") {
                line.clear();
            } else return false;
        } else if (type == XmlNodeType_Text || type == XmlNodeType_CDATA || type == XmlNodeType_Whitespace) {
            const wchar_t* value{};
            UINT length = 0;
            if (FAILED(r->GetValue(&value, &length))) return false;
            if (depth == 3 && slot) line.append(value, length);
            else if (depth != 3 && type != XmlNodeType_Whitespace) return false;
        } else if (type == XmlNodeType_EndElement) {
            // XmlLite counts the closing element itself until the next Read.
            if (depth == 3 && slot) {
                auto text = textLine(line);
                if (!text.empty()) result.entries[slot].lines.push_back(std::move(text));
            } else if (depth == 2 && slot) {
                if (!result.entries[slot].lines.empty()) ++result.configured;
                slot = 0;
            }
        }
    }
    return root && hr == S_FALSE;
}
}

bool Tooltips::load(const fs::path& path) noexcept {
    try {
        *this = {};
        // Read only a local file. No DTD, external entities or remote includes.
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        auto len = input.tellg();
        if (!input || len <= 0 || len > std::streamoff(maxBytes)) return false;
        std::string bytes(static_cast<size_t>(len), '\0');
        if (!input.seekg(0).read(bytes.data(), len)) return false;
        return readXml(bytes);
    } catch (...) { return false; }
}

bool Tooltips::readXml(std::string_view bytes) noexcept {
    try {
        *this = {};
        if (bytes.empty() || bytes.size() > maxBytes) return false;
        ComPtr<IStream> stream;
        stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), UINT(bytes.size())));
        ComPtr<IXmlReader> reader;
        if (!stream || FAILED(CreateXmlReader(IID_PPV_ARGS(&reader), nullptr)) ||
            FAILED(reader->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit)) ||
            FAILED(reader->SetProperty(XmlReaderProperty_MaxElementDepth, 4)) ||
            FAILED(reader->SetInput(stream.Get()))) return false;
        Tooltips parsed;
        if (!parse(reader.Get(), parsed)) return false;
        *this = std::move(parsed);
        return true;
    } catch (...) { return false; }
}

int Tooltips::speedFor(const fs::path& file) const {
    if (_wcsicmp(file.extension().c_str(), L".gif")) return 100;
    const int n = slotNumber(file.stem().native());
    return n > 0 ? entries[n].speed : 100;
}

GifLayout Tooltips::layoutFor(const fs::path& file) const {
    if (_wcsicmp(file.extension().c_str(), L".gif") && _wcsicmp(file.extension().c_str(), L".png")) return {};
    const int n = slotNumber(file.stem().native());
    return n > 0 ? entries[n].layout : GifLayout{};
}

const char* Tooltips::pick(const fs::path& file, std::mt19937& rng, Roll* result) const {
    if (result) *result = {};
    const int n = slotNumber(file.stem().native());
    if (n <= 0) return nullptr;
    const auto& entry = entries[n];
    if (entry.lines.empty()) return nullptr;
    const int value = std::uniform_int_distribution<int>(1, 100)(rng);
    if (result) *result = {entry.chance, value};
    if (value > entry.chance) return nullptr;
    return entry.lines[std::uniform_int_distribution<size_t>(0, entry.lines.size() - 1)(rng)].c_str();
}
}
