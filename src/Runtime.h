#pragma once
#include "Skyrim.h"
#include <Windows.h>
#include <cstring>
#include <span>

namespace se {
// Index MSVC x64 RTTI in the executable's read-only data. A class may have
// secondary tables. Require a single primary table with its own valid locator.
struct RuntimeImage {
    std::span<const std::byte> bytes;
    uintptr_t base;
    struct Region {
        u32 begin{}, length{};
        bool contains(size_t rva, size_t count) const noexcept {
            return rva >= begin && count <= length && rva - begin <= length - count;
        }
    };
    template<class T> T read(size_t offset) const noexcept {
        T value{};
        if (offset <= bytes.size() && sizeof(T) <= bytes.size() - offset)
            std::memcpy(&value,bytes.data()+offset,sizeof(T));
        return value;
    }
    u32 table(const Addresses& r) const noexcept {
        auto dos = read<IMAGE_DOS_HEADER>(0);
        if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0) return 0;
        const auto nt = read<IMAGE_NT_HEADERS64>(dos.e_lfanew);
        if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || nt.OptionalHeader.SizeOfImage != bytes.size() ||
            nt.FileHeader.NumberOfSections > 96) return 0;
        Region ro{}, data{}, code{};
        size_t section = size_t(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64,OptionalHeader) +
                         nt.FileHeader.SizeOfOptionalHeader;
        for (unsigned i=0; i<nt.FileHeader.NumberOfSections; ++i, section+=sizeof(IMAGE_SECTION_HEADER)) {
            auto h = read<IMAGE_SECTION_HEADER>(section);
            Region reg{h.VirtualAddress,h.Misc.VirtualSize};
            if (size_t(reg.begin)+reg.length > bytes.size()) return 0;
            if (!std::memcmp(h.Name,".rdata",7)) ro = reg;
            if (!std::memcmp(h.Name,".data",6)) data = reg;
            if (!std::memcmp(h.Name,".text",6) && reg.length > code.length) code = reg;
        }
        constexpr char name[] = ".?AVLoadingMenu@@";
        if (!data.contains(r.menuType,16+sizeof(name)) ||
            std::memcmp(bytes.data()+r.menuType+16,name,sizeof(name)) ||
            !data.contains(r.renderer,0x78) || !data.contains(r.menuManager,8) ||
            !data.contains(r.dataHandler,8) || !code.contains(r.addSink,1) ||
            !code.contains(r.releaseManaged,1) || !code.contains(r.invokeMember,1)) return 0;
        const size_t end = size_t(ro.begin)+ro.length;
        u32 locator = 0;
        for (size_t pos=ro.begin; pos+24<=end; pos+=4) {
            if (read<u32>(pos+12)!=r.menuType || read<u32>(pos+20)!=pos ||
                read<u32>(pos)!=1 || read<u32>(pos+4) || read<u32>(pos+8) ||
                !ro.contains(read<u32>(pos+16),16)) continue;
            if (locator) return 0;
            locator = u32(pos);
        }
        if (!locator) return 0;
        u32 found = 0;
        for (size_t pos=ro.begin; pos+80<=end; pos+=8) {
            if (read<uintptr_t>(pos)!=base+locator) continue;
            // Slot 6 may already have been chained by a UI plugin.
            if (!code.contains(read<uintptr_t>(pos+8)-base,1) ||
                !read<uintptr_t>(pos+56) || !code.contains(read<uintptr_t>(pos+72)-base,1)) continue;
            if (found) return 0;
            found = u32(pos+8);
        }
        return found;
    }
};
inline void** loadingMenuTable(uintptr_t base, const Addresses& runtimeInfo) {
    auto module = reinterpret_cast<const std::byte*>(base);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module+dos->e_lfanew);
    RuntimeImage image{{module,nt->OptionalHeader.SizeOfImage},base};
    const auto table = image.table(runtimeInfo);
    if (!table) return nullptr;
    auto entries = reinterpret_cast<void**>(base+table);
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(entries[6], &region, sizeof(region)) || region.State != MEM_COMMIT ||
        (region.Protect & PAGE_GUARD) || !(region.Protect & (PAGE_EXECUTE|PAGE_EXECUTE_READ|
            PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return nullptr;
    return entries;
}
}
