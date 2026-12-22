#pragma once
#include "EditorFile.h"
#include "IniEditor.h"
#include "Playback.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace png {
// Optional C ABI from QTR-Modding/SKSE-Menu-Framework-3-API.
// The framework owns the ImGui context and draws the DX11 SRV this frame.
struct MenuAPI {
    struct Point { float x, y; };
    using Callback = void(__stdcall*)();
    void (*add)(const char*, Callback){};
    bool (*button)(const char*,Point){};
    bool (*checkbox)(const char*,bool*){};
    bool (*slider)(const char*,int*,int,int,const char*,int){};
    bool (*input)(const char*,int*,int,int,int){};
    bool (*inputText)(const char*,char*,size_t,int,void*,void*){};
    bool (*edit)(const char*,char*,size_t,Point,int,void*,void*){};
    void (*text)(const char*,const char*){};
    void (*same)(float,float){};
    void (*width)(float){};
    void (*available)(Point*){};
    void (*cursor)(Point*){};
    float (*font)(){};
    void (*separator)(){};
    bool (*combo)(const char*,int*,const char*,int){};
    void (*disable)(bool){};
    void (*enable)(){};
    void (*push)(int){};
    void (*pop)(){};
    bool (*child)(const char*,Point,int,int){};
    void (*endChild)(){};
    void* (*drawList)(){};
    void (*fill)(void*,Point,Point,UINT,float,int){};
    void (*image)(void*,void*,Point,Point,Point,Point,UINT){};
    bool (*canvas)(const char*,Point,int){};
    bool (*active)(){};
    bool (*activated)(){};
    bool (*dragging)(int,float){};
    void (*mouse)(Point*){};
    int (*frame)(){};
    void (*wrap)(float){};
    void (*unwrap)(){};
    bool bind(HMODULE module) {
        if (!module) return false;
#define IMPORT(field, name) field = reinterpret_cast<decltype(field)>(GetProcAddress(module, name)); if (!field) return false
        IMPORT(add,"AddSectionItem");
        IMPORT(button,"igButton");
        IMPORT(checkbox,"igCheckbox");
        IMPORT(slider,"igSliderInt");
        IMPORT(input,"igInputInt");
        IMPORT(inputText,"igInputText");
        IMPORT(edit,"igInputTextMultiline");
        IMPORT(text,"igTextUnformatted");
        IMPORT(same,"igSameLine");
        IMPORT(width,"igSetNextItemWidth");
        IMPORT(available,"igGetContentRegionAvail");
        IMPORT(cursor,"igGetCursorScreenPos");
        IMPORT(font,"igGetFontSize");
        IMPORT(separator,"igSeparator");
        IMPORT(combo,"igCombo_Str");
        IMPORT(disable,"igBeginDisabled");
        IMPORT(enable,"igEndDisabled");
        IMPORT(push,"igPushID_Int");
        IMPORT(pop,"igPopID");
        IMPORT(child,"igBeginChild_Str");
        IMPORT(endChild,"igEndChild");
        IMPORT(drawList,"igGetWindowDrawList");
        IMPORT(fill,"ImDrawList_AddRectFilled");
        IMPORT(image,"ImDrawList_AddImage");
        IMPORT(canvas,"igInvisibleButton");
        IMPORT(active,"igIsItemActive");
        IMPORT(activated,"igIsItemActivated");
        IMPORT(dragging,"igIsMouseDragging");
        IMPORT(mouse,"igGetMousePos");
        IMPORT(frame,"igGetFrameCount");
        IMPORT(wrap,"igPushTextWrapPos");
        IMPORT(unwrap,"igPopTextWrapPos");
#undef IMPORT
        return true;
    }
    void label(const char* s) const { wrap(0); text(s,nullptr); unwrap(); }
    void next() const { same(0,-1); }
    Point space() const { Point p{}; available(&p); return p; }
};

struct Preview {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> resource;
    Playback animation;
    Target size{};
    bool animated = false, paused = false;
    uint64_t lastTick = 0;
    void clear() {
        animation.stop();
        resource.Reset();
        texture.Reset();
        size = {};
        paused = animated = false;
    }
    void load(const fs::path& file, Target screen) {
        clear();
        if (!device || FAILED(device->GetDeviceRemovedReason())) return;
        auto first = decode(file,screen,true,GifLayout{false});
        texture = first.upload(device.Get());
        if (!texture || FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&resource))) return;
        size = first.target;
        if (!context) device->GetImmediateContext(&context);
        lastTick = GetTickCount64();
        animated = first.delayMs && animation.start(first,screen,true,lastTick,{},true);
    }
    void tick(int speed) {
        if (resource && FAILED(device->GetDeviceRemovedReason())) { clear(); return; }
        if (!animated || paused || !resource || !context) return;
        lastTick = GetTickCount64();
        auto frame = animation.poll(lastTick,speed);
        if (frame.target == size && frame.pixels.size() == size_t(size.width)*size.height)
            context->UpdateSubresource(texture.Get(),0,nullptr,frame.pixels.data(),size.width*4,0);
    }
};

struct Editor {
    using Point = MenuAPI::Point;
    MenuAPI ui;
    Options options;
    EditorFile xml;
    IniEditor ini;
    Preview preview;
    Target screen{};
    Updates* updates{};
    std::vector<fs::path> files;
    std::string names;
    int index = 0, slot = 0, jump = 1, lastFrame = -1;
    Tooltips::Entry draft;
    std::vector<std::vector<char>> buffers;
    bool dirty = false, drag = false;
    bool connected = false;
    std::atomic<bool> opened{false};
    Point grab{};
    const char* status = "";
    static inline Editor* instance{};

    static void __stdcall onEvent(int type) noexcept {
        if (type == 1 && instance) instance->opened.store(true);
    }
    bool connect(HMODULE module) {
        connected = ui.bind(module);
        return connected;
    }

    static void __stdcall render() noexcept {
        if (!instance) return;
        try { instance->page(); }
        catch (...) { instance->status = "편집기를 열 수 없습니다. 파일과 설정을 확인하세요."; }
    }
    static void __stdcall renderIni() noexcept {
        if (!instance) return;
        try { instance->ini.page(instance->ui,instance->options); }
        catch (...) { instance->ini.status = "INI 편집 오류. 다시 읽기를 눌러 주세요."; }
    }
    void publish() {
        auto library = std::make_shared<Library>();
        library->tips = xml.tips;
        library->files = files;
        updates->store(std::move(library));
    }
    void buffer(const std::string& line) {
        auto& b = buffers.emplace_back(std::max<size_t>(4096,line.size()+1024), '\0');
        std::copy(line.begin(),line.end(),b.begin());
    }
    void select(int i) {
        preview.clear();
        slot = 0;
        dirty = drag = false;
        buffers.clear();
        if (files.empty()) return;
        index = std::clamp(i,0,int(files.size())-1);
        jump = slot = slotNumber(files[index].stem().native());
        draft = xml.tips.entries[slot];
        if (draft.inherited) draft.chance = xml.tips.defaultChance;
        for (const auto& s : draft.lines) buffer(s);
        if (buffers.empty()) buffer("");
        try { preview.load(files[index],screen); }
        catch (...) { preview.clear(); }
    }
    void refresh(bool apply) {
        int previous = slot;
        bool valid = false;
        try { valid = xml.open(options.tooltipFile); }
        catch (...) { xml.tips = {}; }
        files = findImages(options.folder,options.output);
        names.clear();
        int selected = 0;
        for (int i=0; i<int(files.size()); ++i) {
            if (files[i].parent_path() == options.folder / L"QHD") names += "[QHD] ";
            if (files[i].parent_path() == options.folder / L"FHD") names += "[FHD] ";
            names += files[i].filename().string();
            names += '\0';
            if (slotNumber(files[i].stem().native()) == previous) selected = i;
        }
        select(selected);
        if (valid && apply) publish();
        status = !valid ? "XML 형식이나 중복 번호를 확인하세요. 저장이 잠겼습니다." :
                 apply ? "목록과 XML을 다시 읽었습니다." : "";
    }
    void save() {
        if (!slot || !xml.writable) return;
        const auto& p = draft.layout;
        if (!p.fit && (p.left+p.right >= screen.width || p.top+p.bottom >= screen.height)) {
            status = "여백 합계가 화면 크기보다 작아야 합니다.";
            return;
        }
        draft.lines.clear();
        for (auto& b : buffers) {
            std::string s(b.data());
            auto first = s.find_first_not_of(" \t\r\n");
            if (first == s.npos) continue;
            draft.lines.push_back(s.substr(first,s.find_last_not_of(" \t\r\n")-first+1));
        }
        switch (xml.save(slot,draft)) {
        case EditorFile::Save::ok:
            publish();
            dirty = false;
            status = options.enabled ? "저장 완료. 다음 커스텀 로딩부터 적용됩니다." : "XML 저장 완료. 모드가 비활성화되어 있습니다.";
            break;
        case EditorFile::Save::conflict: status = "XML이 외부에서 변경됐습니다. 변경 취소 후 다시 읽으세요."; break;
        case EditorFile::Save::invalid: status = "XML 검증 실패. 문구와 파일 크기를 확인하세요."; break;
        case EditorFile::Save::io: status = "저장 실패. XML 경로와 쓰기 권한을 확인하세요."; break;
        }
    }
    void changed() { dirty = true; status = "저장하지 않은 변경 사항이 있습니다."; }
    void move(int x, int y, Placement p) {
        auto& l = draft.layout;
        if (l.fit || !p.width || !p.height) return;
        l.position = 0;
        l.left = UINT(std::clamp(x,0,int(screen.width-p.width)));
        l.top = UINT(std::clamp(y,0,int(screen.height-p.height)));
        // Preserve the size even when an oversized source is being downscaled.
        l.right = p.width < (preview.size.width*l.percent+50)/100 ? screen.width-p.width-l.left : 0;
        l.bottom = p.height < (preview.size.height*l.percent+50)/100 ? screen.height-p.height-l.top : 0;
        changed();
    }
    void picture() {
        if (preview.animated && !preview.paused && GetTickCount64() - preview.lastTick > 9000)
            preview.load(files[index],screen);
        preview.tick(draft.speed);
        if (!preview.resource) { ui.label("미리보기를 불러오지 못했습니다."); return; }
        auto size = preview.size;
        auto& l = draft.layout;
        auto rect = l.place(screen,size.width,size.height);
        Point origin{};
        ui.cursor(&origin);
        const float scale = std::max(1.f,ui.space().x)/screen.width;
        Point extent{scale*screen.width,scale*screen.height};
        ui.canvas("##preview",extent,0);
        if (!l.fit && ui.active()) {
            Point mouse{};
            ui.mouse(&mouse);
            Point local{(mouse.x-origin.x)/scale,(mouse.y-origin.y)/scale};
            if (ui.activated()) {
                grab = {local.x-rect.x,local.y-rect.y};
                drag = grab.x >= 0 && grab.y >= 0 && grab.x < rect.width && grab.y < rect.height;
            }
            if (drag && ui.dragging(0,2)) {
                move(int(std::round(local.x-grab.x)),int(std::round(local.y-grab.y)),rect);
                rect = l.place(screen,size.width,size.height);
            }
        } else drag = false;
        auto list = ui.drawList();
        ui.fill(list,origin,{origin.x+extent.x,origin.y+extent.y},0xff000000,0,0);
        Point a{origin.x+rect.x*scale,origin.y+rect.y*scale};
        ui.image(list,preview.resource.Get(),a,{a.x+rect.width*scale,a.y+rect.height*scale},
                 {0,0},{1,1},0xffffffff);
        char info[180];
        std::snprintf(info,sizeof(info),"%s %u x %u    %s %u x %u\nX %u    Y %u",
                      "원본",size.width,size.height,"표시",rect.width,rect.height,rect.x,rect.y);
        ui.label(info);
        if (preview.animated) {
            if (ui.button(preview.paused ? "GIF 재생" : "GIF 일시정지",{})) preview.paused = !preview.paused;
        }
        if (!l.fit) ui.label("그림을 끌어 이동할 수 있습니다. 이동하면 좌측 상단 기준으로 바뀝니다.");
    }

    void settings() {
        auto& l = draft.layout;
        if (slot && !_wcsicmp(files[index].extension().c_str(),L".gif")) {
            ui.label("이 GIF의 재생 속도");
            ui.width(-1);
            if (ui.slider("##gifSpeed",&draft.speed,minGifSpeed,maxGifSpeed,"%d%%",0)) {
                draft.speed = std::clamp(draft.speed,minGifSpeed,maxGifSpeed);
                changed();
            }
            if (ui.button("원래 속도 (100%)",{})) { draft.speed = 100; changed(); }
            ui.label("50%는 절반 속도, 200%는 두 배 속도입니다.");
            ui.separator();
        }
        if (ui.checkbox("화면 맞춤",&l.fit)) changed();
        ui.next();
        if (ui.button("배치 초기화",{})) { l = {}; changed(); }
        if (!l.fit) {
            int percent = int(l.percent);
            ui.width(-1);
            if (ui.slider("##scale",&percent,1,400,"원본 크기 %d%%",0)) {
                l.percent = UINT(std::clamp(percent,1,400));
                changed();
            }
            int pos = int(l.position);
            ui.width(-1);
            if (ui.combo("##anchor",&pos,"왼쪽 위\0상단\0오른쪽 위\0왼쪽\0정중앙\0오른쪽\0왼쪽 아래\0하단\0오른쪽 아래\0",9)) {
                l.position = unsigned(pos);
                changed();
            }
            ui.label("여백 (px)");
            auto editMargin = [&](const char* name, UINT& value, UINT limit) {
                int n = int(value);
                ui.width(ui.space().x*.65f);
                if (ui.input(name,&n,1,10,0)) {
                    value = UINT(std::clamp(n,0,int(limit-1)));
                    changed();
                }
            };
            editMargin("왼쪽",l.left,screen.width);
            editMargin("오른쪽",l.right,screen.width);
            editMargin("위쪽",l.top,screen.height);
            editMargin("아래쪽",l.bottom,screen.height);
        }
        ui.separator();
        ui.label("커스텀 툴팁");
        if (ui.checkbox("XML 공통 확률 사용",&draft.inherited)) {
            if (draft.inherited) draft.chance = xml.tips.defaultChance;
            changed();
        }
        ui.disable(draft.inherited);
        ui.width(-1);
        if (ui.slider("##chance",&draft.chance,0,100,"%d%%",0)) {
            draft.chance = std::clamp(draft.chance,0,100);
            changed();
        }
        ui.enable();
        ui.label("문구 중 하나가 무작위로 선택됩니다. 모두 비우면 게임 설명을 사용합니다.");
        int remove = -1;
        for (int i=0; i<int(buffers.size()); ++i) {
            ui.push(i);
            char name[40];
            std::snprintf(name,sizeof(name),"%s %d","문구",i+1);
            ui.text(name,nullptr);
            ui.next();
            if (ui.button("삭제",{})) remove = i;
            auto& b = buffers[i];
            if (ui.edit("##tip",b.data(),b.size(),{-1,ui.font()*3.3f},0,nullptr,nullptr)) changed();
            ui.pop();
        }
        if (remove >= 0) {
            buffers.erase(buffers.begin()+remove);
            changed();
        }
        if (ui.button("+ 문구 추가",{})) buffer("");
    }
    void page() {
        int now = ui.frame();
        bool reopen = opened.exchange(false) || lastFrame < 0 || now > lastFrame+1;
        lastFrame = now;
        if (reopen && !dirty) refresh(false);
        else if (reopen && slot) preview.load(files[index],screen);
        char title[120];
        std::snprintf(title,sizeof(title),"%s   %u x %u     |     %zu%s","출력",
                      screen.width,screen.height,files.size(),"개 파일");
        ui.label(title);
        if (!options.enabled) ui.label("모드가 꺼져 있습니다. INI 설정에서 활성화하고 게임을 다시 시작하세요.");
        ui.disable(dirty);
        if (!files.empty()) {
            int choice = index, count = int(files.size());
            if (ui.button("<",{})) choice = (choice+count-1)%count;
            ui.next();
            ui.width(std::max(100.f,ui.space().x*.43f));
            ui.combo("##files",&choice,names.c_str(),10);
            ui.next();
            if (ui.button(">",{})) choice = (choice+1)%count;
            if (choice != index) { select(choice); if (xml.writable) status = ""; }
            ui.next();
        }
        bool rescan = ui.button("다시 읽기",{});
        if (files.size() > 1) {
            ui.width(std::max(110.f,ui.space().x*.30f));
            ui.input("번호",&jump,1,10,0);
            ui.next();
            if (ui.button("이동",{})) {
                auto it = std::lower_bound(files.begin(),files.end(),jump,[](const fs::path& file,int id) {
                    return slotNumber(file.stem().native()) < id;
                });
                if (it == files.end() || slotNumber(it->stem().native()) != jump)
                    status = "해당 번호의 파일이 없습니다.";
                else {
                    select(int(it-files.begin()));
                    if (xml.writable) status = "";
                }
            }
        }
        ui.enable();
        if (rescan) refresh(true);
        if (!slot) {
            ui.label("선택한 폴더에 001~1000 번호의 PNG 또는 GIF를 넣고 다시 읽으세요.");
            return;
        }
        ui.disable(!dirty || !xml.writable);
        if (ui.button("XML 저장",{})) save();
        ui.enable();
        ui.next();
        ui.disable(!dirty);
        bool cancel = ui.button("변경 취소",{});
        ui.enable();
        if (cancel) refresh(false);
        if (*status) ui.label(status);
        ui.separator();
        ui.push(slot);
        auto available = ui.space();
        bool split = available.x >= ui.font()*25;
        if (split) {
            bool show = ui.child("preview",{available.x*.51f,0},0,0);
            if (show) picture();
            ui.endChild();
            ui.next();
        } else picture();
        bool show = !split || ui.child("options",{0,0},0,0);
        if (show) {
            ui.disable(!xml.writable);
            settings();
            ui.enable();
        }
        if (split) ui.endChild();
        ui.pop();
    }
    void install(const Options& config, ID3D11Device* device, Updates& channel, Target output) {
        options = config;
        updates = &channel;
        screen = output.width && output.height ? output : Target{1920,1080,DXGI_FORMAT_R8G8B8A8_UNORM};
        preview.device = device;
        instance = this;
        using RegisterEvent = int64_t (*)(void(__stdcall*)(int),float);
        auto framework = GetModuleHandleW(L"SKSEMenuFramework.dll");
        if (framework) {
            auto event = reinterpret_cast<RegisterEvent>(GetProcAddress(framework,"RegisterEventPriority"));
            if (event) event(onEvent,0.f);
        }
        ui.add("PNG Loading Screen/INI 설정",renderIni);
        ui.add("PNG Loading Screen/XML 이미지 편집",render);
    }
};
}
