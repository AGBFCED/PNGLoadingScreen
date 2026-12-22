#include "../src/Plugin.cpp"
#include <dxgi1_2.h>
#include <fstream>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #x); std::exit(1); } } while (false)
using namespace png;

namespace {
// Two pixels, opaque red and transparent cyan.
constexpr unsigned char sample[] = {
    137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,8,6,0,0,0,
    244,34,127,138,0,0,0,17,73,68,65,84,120,156,99,248,207,192,240,159,225,255,
    127,6,0,17,247,3,253,67,206,103,90,0,0,0,0,73,69,78,68,174,66,96,130
};
void fixture(const fs::path& path) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(sample), sizeof sample);
    CHECK(out.good());
}
// Four GIF frames on a 2x1 canvas. Includes partial updates, restore-previous,
// restore-background, transparency and non-uniform delays.
void gifFixture(const fs::path& path) {
    constexpr unsigned char gif[] = {
        'G','I','F','8','9','a',2,0,1,0,0x81,0,0, 0,0,0,255,0,0,0,255,0,0,0,255,
        33,249,4,4,8,0,0,0, 44,0,0,0,0,2,0,1,0,0,2,2,0x4c,0x0a,0,
        33,249,4,12,5,0,0,0,44,1,0,0,0,1,0,1,0,0,2,2,0x54,1,0,
        33,249,4,8,3,0,0,0, 44,0,0,0,0,1,0,1,0,0,2,2,0x5c,1,0,
        33,249,4,5,2,0,0,0, 44,0,0,0,0,2,0,1,0,0,2,2,0x84,0x0a,0,59
    };
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(gif), sizeof gif);
    CHECK(out.good());
}

void checkGif(const fs::path& dir) {
    fs::create_directories(dir);
    auto file = dir / "017.GIF";
    gifFixture(file);
    gifFixture(dir / "001.gif");
    fixture(dir / "001.png");
    gifFixture(dir / "1001.gif");
    gifFixture(dir / "3.gif");
    const auto files = findImages(dir);
    CHECK(files.size() == 2 && files[0].extension() == ".png" && files[1] == file);
    Target target{2, 1, DXGI_FORMAT_R8G8B8A8_UNORM};
    GifReader reader(file, target, true);
    unsigned red = 0xff0000ff, green = 0xff00ff00, blue = 0xffff0000, black = 0xff000000;
    auto first = reader.next();
    CHECK(first.delayMs == 80 && first.pixels[0] == red && first.pixels[1] == red);
    auto second = reader.next();
    CHECK(second.delayMs == 50 && second.pixels[0] == red && second.pixels[1] == green);
    auto third = reader.next();
    CHECK(third.delayMs == 30 && third.pixels[0] == blue && third.pixels[1] == red);
    auto fourth = reader.next();
    CHECK(fourth.delayMs == 20 && fourth.pixels[0] == black && fourth.pixels[1] == green);
    CHECK(reader.next().pixels == first.pixels);
    CHECK(decode(file, target).pixels == first.pixels);
    fixture(dir / "bad.gif");
    CHECK(decode(dir / "bad.gif", target).pixels.empty());
}

void notifySKSE(se::u32 type, void* data = nullptr) {
    se::Message msg{"SKSE", type, 1, data};
    message(&msg);
}
se::Sink* sink = nullptr;
void subscribe(void*, se::Sink* s) { sink = s; }
void checkTips(const fs::path& path) {
    Tooltips tips;
    std::mt19937 rng{17};
    CHECK(tips.load("package/SKSE/Plugins/PNGLoadingScreen/Tooltips.xml"));
    CHECK(tips.configured == 1 && tips.entries[1].chance == 50 && tips.entries[1].lines.size() == 2);
    int custom = 0, first = 0;
    for (int i = 0; i < 10000; ++i) {
        if (const char* line = tips.pick("001.GIF", rng)) {
            ++custom;
            if (tips.entries[1].lines.front() == line) ++first;
        }
    }
    CHECK(custom > 4700 && custom < 5300 && first > 2250 && first < 2750);
    std::printf("Tooltips: %d of 10000 custom, split %d/%d\n", custom, first, custom-first);
    CHECK(!tips.pick("002.png", rng));
    fs::create_directories(path.parent_path());
    std::ofstream(path) << "<Tooltips><Image id='001'><Tip>broken";
    CHECK(!tips.load(path) && !tips.pick("001.png", rng));
    std::ofstream(path) << "<!DOCTYPE Tooltips [<!ENTITY a 'local'>]><Tooltips/>";
    CHECK(!tips.load(path));
    std::ofstream(path) << R"(<Tooltips chance="100">
        <Image id="001"><Tip>  한글 &amp; 문구  </Tip></Image>
        <Image id="002" chance="0"><Tip>hidden</Tip></Image>
        <Image id="003" chance="101"><Tip>bad</Tip></Image>
        <Image id="004" chance="-1"><Tip>bad</Tip></Image>
        <Image id="1"><Tip>bad</Tip></Image>
        <Image id="000"><Tip>bad</Tip></Image>
        <Image id="017" fit="OFF" position="right" marginRight="80"><Tip>GIF 설명</Tip></Image>
        <Image id="100"><Tip><![CDATA[다른 설명]]></Tip></Image>
        </Tooltips>)";
    CHECK(tips.load(path) && tips.configured == 4 && tips.ignored == 4);
    CHECK(std::string(tips.pick("001.png", rng)) == "한글 & 문구");
    CHECK(std::string(tips.pick("100.GIF", rng)) == "다른 설명");
    CHECK(!tips.pick("002.png", rng) && !tips.pick("003.gif", rng));
}

struct MovieView {
    void** vtable;
    std::string visible = "default";
    std::string rendered;
    int releases = 0;
    bool ready = true;
    bool supportsMethod = true;
    bool shown = true;
    double alpha = 100;
    int invokes = 0, sets = 0;
    const char* data = nullptr;
    static bool get(void* ptr, se::MovieValue* value, const char* path) {
        auto view = static_cast<MovieView*>(ptr);
        if (!view->ready) return false;
        if (!std::strcmp(path, "_root.Menu_mc.LoadingTextFader._visible")) {
            value->type = 2;
            value->boolean = view->shown;
            return true;
        }
        if (!std::strcmp(path, "_root.Menu_mc.LoadingTextFader._alpha")) {
            value->type = 3;
            value->number = view->alpha;
            return true;
        }
        if (!std::strcmp(path, "_root.Menu_mc")) {
            value->owner = value->object = view;
            value->type = 0x48;
            return true;
        }
        if (std::strcmp(path, "_root.Menu_mc.LoadingTextFader.LoadingText.textField.text")) return false;
        value->type = 0x44;
        value->owner = view;
        view->data = view->visible.c_str();
        value->managed = &view->data;
        return true;
    }
    static bool invoke(void* owner, void* obj, se::MovieValue* result, const char* name,
                       se::MovieValue* arg, se::u32 count, bool isDisplay) {
        CHECK(owner == obj && !result && count == 1 && arg->type == 4 && isDisplay);
        CHECK(!std::strcmp(name, "SetLoadingText"));
        auto view = static_cast<MovieView*>(owner);
        if (!view->supportsMethod) return false;
        ++view->invokes;
        view->visible = arg->string;
        return true;
    }
    static void set(void* ptr, const char* path, se::MovieValue* value, se::u32 flags) {
        auto view = static_cast<MovieView*>(ptr);
        CHECK(flags == 0 && value->type == 4);
        CHECK(!std::strcmp(path, "_root.Menu_mc.LoadingTextFader.LoadingText.textField.text"));
        ++view->sets;
        view->visible = value->string;
    }
    static void release(void* ptr, se::MovieValue*, void* object) {
        auto view = static_cast<MovieView*>(ptr);
        CHECK(ptr == object || object == &view->data);
        ++view->releases;
    }
};
void* methods[18]{};
int draws = 0;
struct Movie {
    ID3D11DeviceContext* context;
    ID3D11Texture2D* target;
    MovieView* view;
};
static_assert(offsetof(Movie, view) == 0x10);
void vanilla(void* value) {
    ++draws;
    if (auto movie = static_cast<Movie*>(value)) {
        movie->view->rendered = movie->view->visible;
        if (!movie->target) return;
        // Simulate a menu that paints over the entire caption area, even
        // when its own text field was writable but faded out.
        D3D11_TEXTURE2D_DESC d{};
        movie->target->GetDesc(&d);
        D3D11_BOX band{0, d.Height * 3 / 4, 0, d.Width, d.Height, 1};
        std::vector<unsigned> dark(size_t(d.Width) * (d.Height - band.top), 0xff000000);
        movie->context->UpdateSubresource(movie->target, 0, &band, dark.data(), d.Width * 4, 0);
        // A simulated level-meter pixel, drawn by the original movie callback.
        const unsigned green = 0xff00ff00u;
        D3D11_BOX box{1, 1, 0, 2, 2, 1};
        movie->context->UpdateSubresource(movie->target, 0, &box, &green, 4, 0);
    }
}
void earlierHook(void* value) { vanilla(value); }
void send(const char* name, bool open) {
    se::MenuEvent event{name, open};
    CHECK(sink && sink->receive(&event, nullptr) == 0);
}
bool listen(se::u32 handle, const char* name, void (*handler)(se::Message*)) {
    return handle == 7 && std::strcmp(name, "SKSE") == 0 && handler != nullptr;
}

void checkExports() {
    HMODULE dll = LoadLibraryW(L"dist\\PNGLoadingScreen\\SKSE\\Plugins\\PNGLoadingScreen.dll");
    CHECK(dll);
    auto query = reinterpret_cast<decltype(&SKSEPlugin_Query)>(GetProcAddress(dll, "SKSEPlugin_Query"));
    auto load = reinterpret_cast<decltype(&SKSEPlugin_Load)>(GetProcAddress(dll, "SKSEPlugin_Load"));
    CHECK(query && load);
    se::PluginInfo info{};
    static se::Messaging bus{2, listen};
    se::Interface api{0, se::runtime, 0, 0, [](se::u32 id) -> void* { return id == 5 ? &bus : nullptr; },
                      []() { return 7u; }};
    auto version = reinterpret_cast<const se::VersionData*>(GetProcAddress(dll,"SKSEPlugin_Version"));
    CHECK(version && version->dataVersion == 1 && version->pluginVersion == 0xB00);
    CHECK(!std::strcmp(version->name,"PNGLoadingScreen") && !version->independence && !version->independenceEx);
    CHECK(version->compatible[0]==0x01050610 && version->compatible[1]==0x01064920 && !version->compatible[2]);
    api.game = 0x01064920;
    CHECK(load(&api) && query(&api,&info) && info.version == 0xB00);
    api.game = se::runtime;
    CHECK(query(&api, &info) && load(&api) && info.infoVersion == 1 && info.version == 0xB00);
    for (auto other : {0u,0x01064921u,0x010649b1u,0x01062800u,0x01070680u}) {
        api.game = other;
        CHECK(!query(&api, &info) && !load(&api));
    }
    api.game = se::runtime;
    api.isEditor = 1;
    CHECK(!query(&api, &info) && !load(&api));
    FreeLibrary(dll);
}

void checkCapacity(const fs::path& all) {
    fs::create_directories(all);
    std::string xml = "<Tooltips chance='100'>";
    for (int i = 0; i <= 1001; ++i) {
        char id[8];
        std::snprintf(id, sizeof id, "%03d", i);
        if (i%2) gifFixture(all / (std::string(id)+".gif"));
        else fixture(all / (std::string(id)+".png"));
        xml += std::string("<Image id='")+id+"' fit='OFF' position='right'><Tip>"+
               std::string(1100,'a')+id+"</Tip></Image>";
    }
    gifFixture(all / "1000.gif");
    auto files = findImages(all);
    CHECK(files.size()==1000 && files.back().filename()=="1000.png");
    for (int i=1; i<=1000; ++i) {
        CHECK(files[i-1].stem()==slotName(i) && slotNumber(files[i-1].stem().native())==i);
    }
    xml += "<Image id='0001'/></Tooltips>";
    auto path = all / "Tooltips.xml";
    std::ofstream(path,std::ios::binary) << xml;
    EditorFile editor;
    CHECK(xml.size()>1024*1024 && editor.open(path));
    CHECK(editor.tips.configured==1000 && editor.tips.ignored==3 && !editor.tips.duplicates);
    auto last = editor.tips.entries[1000];
    last.lines = {"천 번째 & 마지막"};
    CHECK(editor.save(1001,last)==EditorFile::Save::invalid);
    CHECK(editor.save(1000,last)==EditorFile::Save::ok);
    Tooltips tips;
    CHECK(tips.load(path) && tips.configured==1000 && tips.entries[999].lines.front().ends_with("999"));
    CHECK(tips.layoutFor("1000.png").position==5 && !tips.layoutFor("1000.GIF").fit);
    std::mt19937 rng(1);
    auto line = tips.pick("1000.GIF",rng);
    CHECK(line && last.lines.front()==line && !tips.pick("1001.png",rng) && !tips.pick("0001.png",rng));
    std::puts("PASS: 1000 mixed slots, numeric order, PNG priority, large XML, layout and tip round-trip");
}

void checkUnified() {
    const auto root = fs::absolute(L"build/test-data-1000/unified");
    fs::create_directories(root / "FHD");
    fs::create_directories(root / "QHD");
    gifFixture(root / "001.gif");
    fixture(root / "QHD/001.png");
    gifFixture(root / "QHD/002.gif");
    fixture(root / "FHD/002.png");
    fixture(root / "FHD/003.png");
    gifFixture(root / "1000.gif");
    fixture(root / "1000.png");
    auto files = findImages(root);
    CHECK(files.size()==4 && files[0]==root/"001.gif" && files[1]==root/"QHD/002.gif");
    CHECK(files[2]==root/"FHD/003.png" && files[3]==root/"1000.png");
    CHECK(findImages(root,Output::fhd)[1]==root/"FHD/002.png");
    Target proxy{1706,960,DXGI_FORMAT_R8G8B8A8_UNORM};
    Target qhd{2560,1440,proxy.format},fhd{1920,1080,proxy.format};
    CHECK(outputSize(proxy,true,Output::automatic,qhd)==qhd);
    CHECK(outputSize(proxy,true,Output::qhd,{})==qhd);
    CHECK(outputSize(fhd,false,Output::qhd,qhd)==fhd);
    CHECK(outputSize(proxy,true,Output::automatic,{})==proxy);
    CHECK(parseIni("[General]\nResolution=AUTO").output==Output::automatic);
    Tooltips t;
    CHECK(t.readXml(R"(<Tooltips><Image id="001" speed="10"/><Image id="002" speed="400"/>
       <Image id="003" speed="9" fit="OFF"/><Image id="004" speed="401"/>
       <Image id="005" speed="2x" chance="70"><Tip>keep</Tip></Image></Tooltips>)"));
    CHECK(t.speedFor(L"001.GIF")==10 && t.speedFor(L"001.png")==100 && t.speedFor(L"002.gif")==400);
    CHECK(t.invalidSpeeds==3 && t.speedFor(L"003.gif")==100 && !t.entries[3].layout.fit);
    CHECK(t.entries[5].chance==70 && t.entries[5].lines[0]=="keep");
    FrameClock clock;
    for (int speed : {10,50,100,200,400}) {
        clock.start(1000,80);
        auto end = 1000+8000/speed;
        CHECK(!clock.ready(end-1,speed) && clock.ready(end,speed));
        clock.advance(50);
        CHECK(!clock.ready(end+4999/speed,speed) && clock.ready(end+5000/speed+1,speed));
    }
    clock.start(0,80);
    CHECK(!clock.ready(40,100) && !clock.ready(59,200) && clock.ready(60,200));
    std::puts("PASS: unified slots, legacy precedence, output selection, per-GIF speed and timing");
}

Options checkImages(bool minimize) {
    auto data = fs::absolute(L"build/test-data-1000");
    checkGif(data / "gif");
    auto root = data / L"한글 경로";
    auto folder = root / (minimize ? L"QHD" : L"FHD");
    fs::create_directories(data / L"SKSE/Plugins");
    fs::create_directories(folder / L"sub");
    std::ofstream ini(data / L"SKSE/Plugins/PNGLoadingScreen.ini", std::ios::binary);
    ini << "\xef\xbb\xbf[General]\r\nEnabled=1\nMinimizeRendering=" << (minimize ? "On" : "OFF")
        << "\nImageDirectory=\"한글 경로\"\n";
    if (!minimize) ini << "Resolution=FHD\n";
    ini.close();
    auto opt = readOptions(data);
    checkTips(opt.tooltipFile);
    CHECK(opt.enabled && opt.rendering == (minimize ? Rendering::minimize : Rendering::full) && opt.folder == root);
    auto file = folder / L"001.PNG";
    fixture(file);
    fixture(folder / "100.png");
    for (auto name : {"1.png", "01.png", "0011.png", "000.png", "1001.png", "9999.png", "0001.png",
                      "0a1.png", "003.png.jpg", "fake.jpg", "sub/005.png"}) fixture(folder / name);
    std::ofstream(folder / "047.png") << "invalid";
    const auto files = findImages(folder);
    CHECK(files.size() == 3 && files.front() == file && files.back().filename() == "100.png");
    CHECK(findImages(folder / "missing").empty());
    Target t{2, 3, DXGI_FORMAT_R8G8B8A8_UNORM};
    CHECK(decode(folder / "fake.jpg", t).pixels.empty());
    CHECK(decode(folder / "047.png", t).pixels.empty());
    auto image = decode(file, t);
    CHECK(image.pixels.size() == 6 && image.pixels[2] == 0xff0000ff && image.pixels[3] == 0xff000000);
    CHECK(image.pixels[0] == 0xff000000 && image.pixels[5] == 0xff000000);
    image = decode(file, {6, 1, DXGI_FORMAT_B8G8R8A8_UNORM});
    CHECK(image.pixels.size() == 6 && image.pixels[2] == 0xffff0000 && image.pixels[1] == 0xff000000);
    image = decode(file, {2, 1, DXGI_FORMAT_R10G10B10A2_UNORM});
    CHECK(image.pixels.size() == 2 && image.pixels[0] == 0xc00003ff);
    CHECK(decode(file, {2, 1, DXGI_FORMAT_UNKNOWN}).pixels.empty());
    return opt;
}

void checkPixels(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* buffer,
                 bool png = true, bool fixtureImage = true) {
    ComPtr<ID3D11Texture2D> staging;
    D3D11_TEXTURE2D_DESC read{};
    buffer->GetDesc(&read);
    read.Usage = D3D11_USAGE_STAGING;
    read.BindFlags = read.MiscFlags = 0;
    read.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(device->CreateTexture2D(&read, nullptr, &staging)));
    context->CopyResource(staging.Get(), buffer);
    D3D11_MAPPED_SUBRESOURCE map{};
    CHECK(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map)));
    auto top = static_cast<unsigned*>(map.pData);
    auto middle = top + (map.RowPitch / 4) * (read.Height / 2);
    if (fixtureImage) CHECK(top[0] == 0xff000000);
    CHECK(top[map.RowPitch / 4 + 1] == 0xff00ff00);
    if (png) CHECK(middle[0] == 0xff0000ff && middle[read.Width - 1] == 0xff000000);
    unsigned bright = 0;
    for (UINT y = read.Height * 3 / 4; y < read.Height; ++y) {
        auto row = top + (map.RowPitch / 4) * y;
        for (UINT x = 0; x < read.Width; ++x) {
            if ((row[x] & 255) > 175 && ((row[x] >> 8) & 255) > 175 && ((row[x] >> 16) & 255) > 175) {
                CHECK(x > read.Width / 5 && x < read.Width * 4 / 5);
                ++bright;
            }
        }
    }
    CHECK(bright == 0); // no separate subtitle strip over the original UI
    context->Unmap(staging.Get(), 0);
}


void checkLayouts(const fs::path& dir, ID3D11Device* device, ID3D11DeviceContext* context) {
    const auto file = dir / "gif/017.GIF";
    const auto config = dir / "layout.xml";
    const char* anchors[]{"top-left","top","top-right","left","center","right","bottom-left","bottom","bottom-right"};
    std::ofstream out(config);
    out << "<Tooltips>";
    for (int i = 0; i < 9; ++i)
        out << "<Image id='00" << i+1 << "' fit='off' position='" << anchors[i]
            << "' margin='1' marginLeft='3' marginBottom='2'/>";
    out << R"(<Image id="010" fit="ON" position="right" margin="5"/>
        <Image id="011" fit="OFF" position="bad"><Tip>kept</Tip></Image>
        <Image id="012" fit="OFF" marginLeft="-1"/>
        <Image id="013" fit="xxx"/>
        <Image id="014" fit="OFF" margin="99999999999"/>
        <Image id="015" fit="OFF" position="bottom-right"/>
        <Image id="017" fit="OFF" position="RIGHT" chance="0"><Tip>never</Tip></Image>
        </Tooltips>)";
    out.close();
    Tooltips xml;
    CHECK(xml.load(config) && xml.invalidLayouts == 4);
    CHECK(xml.layoutFor("011.gif").fit && xml.entries[11].lines.size() == 1);
    CHECK(!xml.layoutFor("017.PNG").fit && !xml.layoutFor(file).fit && xml.layoutFor(file).position == 5);
    CHECK(xml.layoutFor("020.gif").fit && !xml.layoutFor("001.PNG").fit);
    const Target target{20,14,DXGI_FORMAT_R8G8B8A8_UNORM};
    CHECK((xml.layoutFor("010.gif").place(target, 2,1) == Placement{0,2,20,10}));
    CHECK((xml.layoutFor("015.gif").place(target, 50,25) == Placement{0,4,20,10}));
    CHECK((xml.layoutFor("001.gif").place(target, 50,25) == Placement{3,1,16,8}));
    auto large = xml.layoutFor("009.gif");
    CHECK((large.place({2560,1440,target.format},640,360) == Placement{1919,1078,640,360}));
    CHECK((large.place({1920,1080,target.format},640,360) == Placement{1279,718,640,360}));
    CHECK((GifLayout{}.place({2560,1440,target.format},640,360) == Placement{0,0,2560,1440}));
    CHECK((GifLayout{}.place({1920,1080,target.format},640,360) == Placement{0,0,1920,1080}));
    large.bottom = 5000;
    CHECK((large.place(target,2,1) == Placement{18,13,2,1}));

    Background bg;
    bg.device = device;
    bg.context = context;
    CHECK(SUCCEEDED(device->CreateDeferredContext(0, &bg.deferred)));
    CHECK(SUCCEEDED(device->CreateVertexShader(backgroundVS, sizeof backgroundVS, nullptr, &bg.vertex)));
    CHECK(SUCCEEDED(device->CreatePixelShader(backgroundPS, sizeof backgroundPS, nullptr, &bg.pixel)));
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxAnisotropy = 1;
    CHECK(SUCCEEDED(device->CreateSamplerState(&sd, &bg.sampler)));
    bg.canScale = true;
    CHECK(bg.upload(decode(file,target,true)));
    Surface surface;
    surface.size = target;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = target.width;
    d.Height = target.height;
    d.Format = target.format;
    d.ArraySize = d.MipLevels = d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_RENDER_TARGET;
    CHECK(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&surface.buffer)));
    ComPtr<ID3D11Texture2D> staging;
    d.BindFlags = 0;
    d.Usage = D3D11_USAGE_STAGING;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&staging)));
    for (int i = 0; i < 11; ++i) {
        auto layout = xml.entries[i == 10 ? 15 : i+1].layout;
        auto cpu = decode(file, target, false, layout);
        CHECK(cpu.pixels.size() == 280 && bg.paint(surface,layout));
        context->CopyResource(staging.Get(),surface.buffer.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        CHECK(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)));
        for (UINT y=0; y<14; ++y) for (UINT x=0; x<20; ++x) {
            UINT left = i == 10 ? 18 : 3 + (i%3)*7;
            UINT top = i == 10 ? 13 : 1 + (i/3)*5;
            bool red = i == 9 ? y>=2 && y<12 : x>=left && x<left+2 && y==top;
            auto actual = static_cast<unsigned*>(map.pData)[y*(map.RowPitch/4)+x];
            CHECK(actual == (red ? 0xff0000ffu : 0xff000000u));
            CHECK(cpu.pixels[y*20+x] == actual);
        }
        context->Unmap(staging.Get(),0);
    }
    // Same-size source would normally take the direct-copy shortcut.
    Image same{file,target,std::vector<uint32_t>(280,0xff0000ff)};
    CHECK(bg.upload(same) && bg.paint(surface,xml.entries[1].layout));
    context->CopyResource(staging.Get(), surface.buffer.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    CHECK(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)));
    auto pixels = static_cast<unsigned*>(map.pData);
    CHECK(pixels[0]==0xff000000 && pixels[map.RowPitch/4 + 3]==0xff0000ff);
    context->Unmap(staging.Get(),0);
    std::puts("PASS: GIF 9 anchors, fit, margins, XML validation, D3D and WIC pixel equality");
}


namespace mockui {
using Point = MenuAPI::Point;
int frame = 0, disabled = 0, images = 0, ids = 0;
MenuAPI::Callback callback{}, iniCallback{};
void bind(MenuAPI& api) {
    api.add = [](const char* path,MenuAPI::Callback f) {
        if (std::string(path)=="PNG Loading Screen/INI 설정") iniCallback = f;
        else { CHECK(std::string(path) == "PNG Loading Screen/XML 이미지 편집"); callback = f; }
    };
    api.button = [](const char* title,Point) {
        if (disabled) return false;
        return (frame>=7 && frame<=9 && !std::strcmp(title,"이동")) ||
               (frame==12 && !std::strcmp(title,"INI 저장")) ||
               (frame==3 && !std::strcmp(title,"XML 저장")) || (frame==4 && !std::strcmp(title,">")) ||
               (frame==5 && !std::strcmp(title,"GIF 일시정지")) || (frame==6 && !std::strcmp(title,"GIF 재생"));
    };
    api.checkbox = [](const char*,bool* value) {
        if (frame != 1 || disabled) return false;
        *value = false;
        return true;
    };
    api.slider = [](const char* id,int* v,int,int,const char*,int) {
        if (frame==10 && !disabled && !std::strcmp(id,"##gifSpeed")) { *v = 175; return true; }
        if (frame==11 && !disabled) { *v = 88; return true; }
        if (frame!=1 || disabled) return false;
        *v = !std::strcmp(id,"##chance") ? 73 : 200;
        return true;
    };
    api.input = [](const char* name,int* value,int,int,int) {
        if (disabled || frame<7 || frame>9 || std::strcmp(name,"번호")) return false;
        *value = frame==7 ? 1 : frame==8 ? 500 : 1000;
        return true;
    };
    api.inputText = [](const char*,char*,size_t,int,void*,void*){return false;};
    api.edit = [](const char*,char* b,size_t n,Point,int,void*,void*) {
        if (frame!=1 || disabled) return false;
        strcpy_s(b,n,"호수 & 산 <테스트>\n둘째 줄");
        return true;
    };
    api.text = [](const char*,const char*){};
    api.same = [](float,float){};
    api.width = [](float){};
    api.available = [](Point* p){*p={1280,750};};
    api.cursor = [](Point* p){*p={0,0};};
    api.font = [](){return 32.f;};
    api.separator = [](){};
    api.combo = [](const char*,int*,const char*,int){return false;};
    api.disable = [](bool value){disabled = value ? 1 : 0;};
    api.enable = [](){disabled = 0;};
    api.push = [](int){++ids;};
    api.pop = [](){--ids;};
    api.child = [](const char*,Point,int,int){return true;};
    api.endChild = [](){};
    api.drawList = []()->void* {return &images;};
    api.fill = [](void*,Point,Point,UINT,float,int){};
    api.image = [](void*,void* srv,Point a,Point b,Point,Point,UINT) {
        CHECK(srv && b.x > a.x && b.y > a.y);
        ++images;
    };
    api.canvas = [](const char*,Point,int){return false;};
    api.active = [](){return frame == 2;};
    api.activated = [](){return frame == 2;};
    api.dragging = [](int,float){return false;};
    api.mouse = [](Point* p){*p={640,360};};
    api.frame = [](){return frame;};
    api.wrap = [](float){};
    api.unwrap = [](){};
}
}

void checkEditor(ID3D11Device* device) {
    auto dir = fs::absolute("build/test-data-1000/editor");
    Options opt;
    opt.folder = dir;
    opt.tooltipFile = dir / "Tooltips.xml";
    opt.iniFile = dir / "SKSE/Plugins/PNGLoadingScreen.ini";
    opt.rendering = Rendering::random;
    fs::create_directories(opt.iniFile.parent_path());
    std::string ini = "\xef\xbb\xbf; 기존 설정\r\n[General]\r\nMinimizeRendering=RANDOM\r\n"
                      "CustomScreenChance=20\r\nImageDirectory=\".\"\r\nExtra=keep\r\n[Other]\r\nEnabled=OFF\r\n";
    std::ofstream(opt.iniFile,std::ios::binary) << ini;
    opt.folder = readOptions(dir).folder;
    fs::create_directories(opt.folder);
    fixture(opt.folder / "001.png");
    gifFixture(opt.folder / "1000.gif");
    gifFixture(opt.folder / "001.gif");
    gifFixture(opt.folder / "1001.gif");
    const std::string kept = R"(<Image id="1000" chance="83"><Tip><![CDATA[한글 <Image/>]]></Tip></Image>)";
    std::string original = "\xef\xbb\xbf<Tooltips chance='42'>\n<!-- <Image id='003'/> -->\n" +
        kept + "\n<Image id='001' description='>' />\n</Tooltips>";
    std::ofstream(opt.tooltipFile,std::ios::binary) << original;
    // The plugin retains the editor and its worker for the process lifetime.
    static Editor e;
    static Updates updates;
    mockui::bind(e.ui);
    e.install(opt,device,updates,{2560,1440,DXGI_FORMAT_R8G8B8A8_UNORM});
    CHECK(mockui::callback && mockui::iniCallback && mockui::callback!=mockui::iniCallback);
    mockui::frame = 11;
    mockui::iniCallback();
    CHECK(e.ini.loaded && e.ini.dirty && e.ini.draft.customScreenChance==88);
    CHECK(SettingsFile::read(opt.iniFile)==ini);
    mockui::frame = 12;
    mockui::iniCallback();
    CHECK(!e.ini.dirty && readOptions(dir).customScreenChance==88);
    CHECK(SettingsFile::read(opt.iniFile.wstring()+L".bak")==ini);
    CHECK(SettingsFile::read(opt.tooltipFile)==original);
    int chance = 20;
    auto mode = opt.rendering;
    e.ini.apply(mode,chance);
    CHECK(chance==88 && mode==Rendering::random);
    e.ini.draft.rendering=Rendering::full;
    e.ini.save(opt);
    e.ini.apply(mode,chance);
    CHECK(mode==Rendering::full);
    e.ini.draft.rendering=Rendering::minimize;
    e.ini.draft.enabled=false;
    e.ini.draft.output=Output::fhd;
    strcpy_s(e.ini.directory.data(),e.ini.directory.size(),"그림 경로");
    e.ini.save(opt);
    e.ini.apply(mode,chance);
    CHECK(mode==Rendering::full);
    auto saved = readOptions(dir);
    CHECK(!saved.enabled && saved.output==Output::fhd && saved.rendering==Rendering::minimize &&
          saved.folder==dir/L"그림 경로");
    auto content = *SettingsFile::read(opt.iniFile);
    CHECK(content.starts_with("\xef\xbb\xbf; 기존 설정") && content.find("Extra=keep\r\n")!=content.npos &&
          content.ends_with("[Other]\r\nEnabled=OFF\r\n"));
    std::ofstream(opt.iniFile,std::ios::app)<<"; edit";
    e.ini.change();
    e.ini.save(opt);
    CHECK(e.ini.dirty && SettingsFile::read(opt.iniFile)==content+"; edit");
    e.ini.open(opt.iniFile);
    CHECK(e.ini.loaded && !e.ini.dirty && !e.ini.draft.enabled);
    CHECK(parseIni(e.ini.updated("images")).folder=="images");
    CHECK(!IniEditor::valid("\n[Other]") && !IniEditor::valid("  "));
    std::puts("PASS: INI and XML pages, five settings, live chance/mode, restart guard, backup and conflict detection");
    for (int i=1; i<=9; ++i) {
        mockui::frame = i;
        mockui::callback();
        CHECK(mockui::ids == 0 && mockui::images == i && e.files.size()==2);
        if (i==1) {
            CHECK(e.slot == 1 && e.dirty && e.draft.layout.percent == 200 && !e.draft.layout.fit);
            CHECK(e.preview.size.width == 2 && e.preview.size.height == 1);
            auto bounds = e.draft.layout.place(e.screen,2,1);
            CHECK(bounds.width==4 && bounds.height==2);
            e.move(123,456,bounds);
            CHECK(EditorFile::read(opt.tooltipFile) == original);
        }
        if (i==3) CHECK(!e.dirty && updates.load());
        if (i==4) CHECK(e.slot == 1000 && e.preview.animated && e.draft.chance == 83);
        if (i==5) CHECK(e.preview.paused);
        if (i==6) CHECK(!e.preview.paused);
        if (i==7 || i==8) CHECK(e.slot==1 && !e.preview.animated);
        if (i==9) CHECK(e.slot==1000 && e.preview.animated);
    }
    auto updated = updates.exchange(nullptr);
    CHECK(updated && updated->files.size()==2);
    auto& entry = updated->tips.entries[1];
    CHECK(entry.layout.left==123 && entry.layout.top==456 && entry.layout.percent==200);
    CHECK(entry.lines.size()==1 && entry.lines.front()=="호수 & 산 <테스트>\n둘째 줄");
    CHECK(entry.chance == 73 && !entry.inherited);
    auto bytes = *EditorFile::read(opt.tooltipFile);
    CHECK(bytes.find(kept)!=bytes.npos && bytes.find("&lt;테스트&gt;")!=bytes.npos);
    CHECK(bytes.find("<!-- <Image id='003'/> -->")!=bytes.npos);
    CHECK(EditorFile::read(dir / "Tooltips.xml.bak")==original);
    mockui::frame = 10;
    mockui::callback();
    CHECK(e.dirty && e.draft.speed==175 && e.preview.animated);
    e.save();
    CHECK(!e.dirty && updates.load()->tips.speedFor(L"1000.GIF")==175);
    e.refresh(false);
    CHECK(e.draft.speed==175 && e.draft.chance==83);
    bytes = *EditorFile::read(opt.tooltipFile);
    CHECK(bytes.find("speed=\"175\"")!=bytes.npos && e.xml.tips.entries[1].speed==100);
    e.preview.clear();
    EditorFile x;
    CHECK(x.open(opt.tooltipFile));
    std::ofstream(opt.tooltipFile,std::ios::app)<<" ";
    CHECK(x.save(1,entry)==EditorFile::Save::conflict);
    CHECK(EditorFile::read(opt.tooltipFile)==bytes+" ");
    for (const char* xml : {"<Tooltips>", "<Tooltips><Image id='003'/><Image id='003'/></Tooltips>"}) {
        std::ofstream(opt.tooltipFile)<<xml;
        CHECK(!x.open(opt.tooltipFile) && x.save(1,entry)==EditorFile::Save::invalid);
        CHECK(EditorFile::read(opt.tooltipFile)==xml);
    }
    std::ofstream(opt.tooltipFile)<<"<Tooltips chance='0'/>";
    CHECK(x.open(opt.tooltipFile) && x.save(1000,entry)==EditorFile::Save::ok);
    CHECK(x.tips.entries[1000].chance == 73 && x.tips.defaultChance==0);
    Tooltips::Entry fresh;
    CHECK(x.save(3,fresh)==EditorFile::Save::ok && x.tips.entries[3].defined);
    CHECK(x.tips.entries[3].chance==0 && x.tips.entries[3].inherited && x.tips.entries[3].lines.empty());
    CHECK(x.save(3,entry)==EditorFile::Save::ok && x.tips.entries[3].lines==entry.lines);
    std::puts("PASS: framework mock, PNG/GIF previews, selection, placement, pause, UTF-8 edit, XML backup and conflict guard");
}

void checkProxy(Player& player, Display display, MovieView& view) {
    auto& bg = player.background;
    CHECK(bg.uiCopy && !bg.canScale && !bg.deferred && !bg.vertex && !bg.pixel);
    auto dev = bg.device.Get();
    auto ctx = bg.context.Get();
    ComPtr<ID3D11Texture2D> proxy, ui, other, staging;
    ComPtr<ID3D11RenderTargetView> proxyView, uiView, otherView;
    CHECK(SUCCEEDED(bg.chain->GetBuffer(0,IID_PPV_ARGS(&proxy))));
    CHECK(SUCCEEDED(dev->CreateRenderTargetView(proxy.Get(),nullptr,&proxyView)));
    D3D11_TEXTURE2D_DESC d{};
    proxy->GetDesc(&d);
    CHECK(d.Width==1706 && d.Height==960);
    d.Width=2560;
    d.Height=1440;
    d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    d.MiscFlags=D3D11_RESOURCE_MISC_SHARED;
    CHECK(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&ui)));
    CHECK(SUCCEEDED(dev->CreateRenderTargetView(ui.Get(),nullptr,&uiView)));
    d.MiscFlags=0;
    CHECK(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&other)));
    CHECK(SUCCEEDED(dev->CreateRenderTargetView(other.Get(),nullptr,&otherView)));
    d.BindFlags=0;
    d.Usage=D3D11_USAGE_STAGING;
    d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,&staging)));
    auto matches = [&](const Image& ref) {
        ctx->CopyResource(staging.Get(),ui.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        CHECK(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)));
        for (UINT y=0; y<d.Height; ++y)
            CHECK(!std::memcmp(static_cast<BYTE*>(map.pData)+size_t(y)*map.RowPitch,
                               ref.pixels.data()+size_t(y)*d.Width,d.Width*4));
        ctx->Unmap(staging.Get(),0);
    };
    Movie movie{ctx,nullptr,&view};
    notifySKSE(se::preLoadGame);
    ctx->OMSetRenderTargets(1,uiView.GetAddressOf(),nullptr);
    for (int i=0; i<8; ++i) {
        send("Loading Menu",true);
        display(&movie);
        CHECK(player.frames==1 && player.previous==bg.source && player.gifStart.delayMs==80);
        CHECK(view.rendered=="GIF 설명");
        matches(player.gifStart);
        if (!i) {
            GifReader ref(player.current,bg.source,false,player.layout);
            ref.next();
            auto second = ref.next();
            Image next;
            for (int j=0; j<300 && next.pixels.empty(); ++j) {
                Sleep(5);
                next=player.animation.poll(UINT64_MAX);
            }
            CHECK(next.patch==player.layout.place(bg.source,2,1) && next.pixels.size()==2);
            CHECK(!next.upload(dev));
            CHECK(bg.update(next) && bg.paint(bg.destination()));
            matches(second);
            next.patch.x=UINT_MAX;
            CHECK(!bg.update(next));
        }
        send("Loading Menu",false);
        display(&movie);
        CHECK(!player.frames && player.animation.poll(UINT64_MAX).pixels.empty());
    }
    send("Loading Menu",true);
    ctx->OMSetRenderTargets(1,proxyView.GetAddressOf(),nullptr);
    display(&movie);
    ctx->OMSetRenderTargets(1,otherView.GetAddressOf(),nullptr);
    display(&movie);
    ID3D11RenderTargetView* mrt[]{uiView.Get(),otherView.Get()};
    ctx->OMSetRenderTargets(2,mrt,nullptr);
    display(&movie);
    CHECK(!player.frames && player.skippedUi==3);
    D3D11_VIEWPORT viewport{0,0,2560,1440,0,1};
    ctx->RSSetViewports(1,&viewport);
    ctx->OMSetRenderTargets(1,otherView.GetAddressOf(),nullptr);
    display(&movie);
    CHECK(player.frames==1 && player.skippedUi==3 && view.rendered=="GIF 설명");
    send("Loading Menu",false);
    CHECK(bg.submitted == Background::queueLimit && bg.cursor == 1);
    const auto oldSequence = player.sequence.load();
    send("Loading Menu",true);
    const int before = draws;
    CHECK(!player.renderingFrame.test_and_set());
    display(&movie);
    player.renderingFrame.clear();
    CHECK(draws==before+1 && !player.frames && bg.cursor==1);
    CHECK(!player.gpuReady(S_FALSE) && player.gpuBusy==1 && player.gpuReady(S_OK));
    display(&movie);
    CHECK(player.frames==1 && bg.cursor==2);
    CHECK(!player.gpuReady(DXGI_ERROR_DEVICE_REMOVED));
    CHECK(!player.gpuReady(S_OK) && player.gpuFailure==DXGI_ERROR_DEVICE_REMOVED);
    display(&movie);
    CHECK(draws==before+3 && player.frames==1 && bg.cursor==2);
    send("Loading Menu",false);
    send("Loading Menu",true);
    CHECK(!player.currentMenu(oldSequence) && !player.gpuBusy);
    display(&movie);
    CHECK(draws==before+4 && !player.frames && bg.cursor==2);
    send("Loading Menu",false);
    CHECK(player.animation.poll(UINT64_MAX).pixels.empty());
    std::puts("PASS: GPU query ring, simulated busy/removed device, re-entry and stale menu guard");
    ctx->OMSetRenderTargets(0,nullptr,nullptr);
    std::puts("PASS: 8 first-frame QHD loads, GIF region updates, skip proxy/MRT, UI retry and close");
}

void checkRenderer(Options opt, const fs::path& realImage = {}, const fs::path& xml = {}, bool upscaler=false) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
          D3D11_SDK_VERSION, &device, nullptr, &context)));
    ComPtr<IDXGIFactory2> factory;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = opt.output != Output::fhd ? 1706 : 1920;
    desc.Height = opt.output != Output::fhd ? 960 : 1080;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    ComPtr<IDXGISwapChain1> chain;
    CHECK(SUCCEEDED(factory->CreateSwapChainForComposition(device.Get(), &desc, nullptr, &chain)));
    methods[16] = reinterpret_cast<void*>(MovieView::set);
    methods[17] = reinterpret_cast<void*>(MovieView::get);
    if (realImage.empty()) checkEditor(device.Get());
    if (realImage.empty()) checkLayouts(fs::absolute(L"build/test-data-1000"),device.Get(),context.Get());
    if (!realImage.empty()) {
        Background bg;
        CHECK(bg.initialize(chain.Get(), Output::automatic));
        if (!_wcsicmp(realImage.extension().c_str(), L".gif")) {
            for (UINT h : {1440u,1080u}) {
                const Target size{h * 16 / 9,h,DXGI_FORMAT_R8G8B8A8_UNORM};
                Surface s;
                s.size = size;
                D3D11_TEXTURE2D_DESC d{};
                d.Width = size.width;
                d.Height = h;
                d.Format = size.format;
                d.ArraySize = d.MipLevels = d.SampleDesc.Count = 1;
                d.BindFlags = D3D11_BIND_RENDER_TARGET;
                CHECK(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&s.buffer)));
                d.BindFlags = 0;
                d.Usage = D3D11_USAGE_STAGING;
                d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                ComPtr<ID3D11Texture2D> staging;
                CHECK(SUCCEEDED(device->CreateTexture2D(&d,nullptr,&staging)));
                GifLayout layout{false,8,0,0,80,180};
                GifReader raw(realImage,size,true), software(realImage,size,false,layout);
                for (int j=0; j<2; ++j) {
                    auto frame = raw.next(), ref = software.next();
                    CHECK(!ref.pixels.empty() && bg.upload(frame));
                    CHECK(bg.paint(s,{})); // fit ON
                    auto fit = GifLayout{}.place(size,frame.target.width,frame.target.height);
                    CHECK(fit.width == size.width || fit.height == size.height);
                    CHECK(bg.paint(s,layout));
                    auto rect = layout.place(size,frame.target.width,frame.target.height);
                    std::printf("GIF %ux%u fit %ux%u, OFF x=%u y=%u w=%u h=%u\n",
                        size.width,h,fit.width,fit.height,rect.x,rect.y,rect.width,rect.height);
                    if (rect.width != frame.target.width || rect.height != frame.target.height) continue;
                    context->CopyResource(staging.Get(),s.buffer.Get());
                    D3D11_MAPPED_SUBRESOURCE map{};
                    CHECK(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)));
                    for (UINT y=0; y<h; ++y)
                        CHECK(!std::memcmp(static_cast<BYTE*>(map.pData)+size_t(y)*map.RowPitch,
                                           ref.pixels.data()+size_t(y)*size.width,size.width*4));
                    context->Unmap(staging.Get(),0);
                }
            }
        }
        CHECK(bg.upload(decode(realImage, bg.source)));
        auto surface = bg.destination();
        CHECK(bg.paint(surface));
        CHECK(surface.size.width == 1706 && surface.size.height == 960);
        if (!xml.empty()) {
            Tooltips tips;
            CHECK(tips.load(xml));
            Background outputBg;
            CHECK(outputBg.initialize(chain.Get(),Output::qhd,true));
            CHECK(outputBg.upload(decode(realImage,outputBg.source,false,tips.layoutFor(realImage))));
            int slot = std::stoi(realImage.stem().wstring());
            CHECK(slot > 0 && slot <= maxSlot && !tips.entries[slot].lines.empty());
            D3D11_TEXTURE2D_DESC d{};
            surface.buffer->GetDesc(&d);
            d.Width = 2560;
            d.Height = 1440;
            d.BindFlags = D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            d.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
            ComPtr<ID3D11Texture2D> ui;
            ComPtr<ID3D11RenderTargetView> view;
            CHECK(SUCCEEDED(device->CreateTexture2D(&d, nullptr, &ui)));
            CHECK(SUCCEEDED(device->CreateRenderTargetView(ui.Get(), nullptr, &view)));
            context->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
            MovieView hidden{methods};
            Movie movie{context.Get(), ui.Get(), &hidden};
            se::LoadingText native;
            uint64_t id = 0;
            for (auto& line : tips.entries[slot].lines) {
                auto output = outputBg.destination();
                CHECK(output.bound && outputBg.paint(output));
                CHECK(native.sync(&movie,MovieView::release,MovieView::invoke,++id,line.c_str()) ==
                      se::LoadingText::Result::method);
                vanilla(&movie);
                CHECK(hidden.rendered == line);
                checkPixels(device.Get(), context.Get(), ui.Get(), false, false);
            }
            context->OMSetRenderTargets(0, nullptr, nullptr);
            std::printf("PASS: slot %03d, %zu XML captions in mock native UI at QHD\n", slot, tips.entries[slot].lines.size());
        }
        bg.canScale = false;
        bg.source = surface.size;
        CHECK(bg.upload(decode(realImage, bg.source)));
        CHECK(bg.paint(bg.destination()));
        std::puts("PASS: user image, QHD to 1706x960, GPU scaling and direct-copy fallback");
        return;
    }
    se::NifData nif{&draws};
    se::LoadScreen form{};
    form.formType = 81;
    form.nif = &nif;
    se::LoadScreen* forms[]{nullptr, &form};
    se::Screens screens{forms, 2, 0, 2, 0};
    static void* table[9]{};
    const bool minimize = opt.rendering == Rendering::minimize;
    table[6] = reinterpret_cast<void*>(minimize ? earlierHook : vanilla);
    auto slots = *reinterpret_cast<void***>(chain.Get());
    void* originalPresent = slots[8];
    void* originalResize = slots[13];
    auto start = [&](Options options) {
        return activate(chain.Get(), options, &draws, subscribe, &screens, table, opt.output != Output::fhd ? se::ae1170 : se::se97,upscaler);
    };
    auto invalid = opt;
    invalid.enabled = false;
    CHECK(!start(invalid));
    invalid = opt;
    invalid.folder /= L"invalid";
    fs::create_directories(invalid.folder);
    std::ofstream(invalid.folder / "073.png") << "invalid";
    CHECK(!start(invalid) && !sink && nif.model);
    CHECK(start(opt) && sink && (nif.model == nullptr) == minimize);
    auto display = reinterpret_cast<Display>(table[6]);
    auto player = active.load();
    CHECK(player->modelsSuppressed == minimize);
    player->releaseValue = MovieView::release;
    player->invokeValue = MovieView::invoke;
    MovieView view{methods};
    CHECK(slots[8] == originalPresent && slots[13] == originalResize);
    CHECK(player->background.source.width == (upscaler ? 2560u : desc.Width));
    if (upscaler) return checkProxy(*player,display,view);
    send("InventoryMenu", true);
    CHECK(!player->open && !player->frames);
    auto wait = [&] {
        for (int i = 0; i < 500 && player->state == Player::Prefetch::busy; ++i) Sleep(10);
        CHECK(player->state == Player::Prefetch::ready);
    };
    if (opt.rendering == Rendering::random) {
        notifySKSE(se::preLoadGame);
        player->screenRandom.seed(3811);
        auto expected = player->screenRandom;
        int native = 0, custom = 0;
        ComPtr<ID3D11Texture2D> buffer, staging;
        ComPtr<ID3D11RenderTargetView> rtv;
        CHECK(SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer))));
        CHECK(SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, &rtv)));
        D3D11_TEXTURE2D_DESC read{};
        buffer->GetDesc(&read);
        read.Usage = D3D11_USAGE_STAGING;
        read.BindFlags = read.MiscFlags = 0;
        read.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        CHECK(SUCCEEDED(device->CreateTexture2D(&read, nullptr, &staging)));
        Movie movie{context.Get(), buffer.Get(), &view};
        fs::path prior;
        for (int i = 0; i < 16; ++i) {
            player->customScreenChance = i == 0 ? 0 : i == 15 ? 100 : opt.customScreenChance;
            bool choose = std::uniform_int_distribution<int>(1, 100)(expected) <= player->customScreenChance;
            const float color[4] = {0, 0, 1, 1};
            context->ClearRenderTargetView(rtv.Get(), color);
            auto tipBefore = player->tipRandom;
            auto imageBefore = player->current;
            auto previousDraw = player->lastDraw;
            const int before = draws;
            send("Loading Menu", true);
            for (int frame = 0; frame < 3; ++frame) {
                display(&movie);
                CHECK(player->screenRandom == expected && player->customScreen == choose);
                CHECK(view.visible == (choose ? player->selectedTip : "default"));
            }
            CHECK(draws == before + 3 && nif.model == &draws);
            if (choose) {
                ++custom;
                CHECK(player->frames == 3 && view.rendered != "default");
                CHECK(prior.empty() || prior != player->current);
                prior = player->current;
                checkPixels(device.Get(), context.Get(), buffer.Get());
                wait();
            } else {
                ++native;
                CHECK(!player->frames && !player->writes && view.rendered == "default" && !player->selectedTip);
                CHECK(player->tipRandom == tipBefore && player->current == imageBefore);
                CHECK(player->lastDraw == previousDraw);
                context->CopyResource(staging.Get(), buffer.Get());
                D3D11_MAPPED_SUBRESOURCE map{};
                CHECK(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map)));
                auto pixels = static_cast<unsigned*>(map.pData);
                CHECK(pixels[0] == 0xffff0000 && pixels[map.RowPitch / 4 + 1] == 0xff00ff00);
                context->Unmap(staging.Get(), 0);
            }
            send("Loading Menu", false);
        }
        CHECK(native > 1 && custom > 1);
        std::printf("PASS: RANDOM, %d native / %d custom, no mid-load switches, original models and UI retained\n", native, custom);
        return;
    }
    fs::path first;
    {
        ComPtr<ID3D11Texture2D> buffer;
        CHECK(SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&buffer))));
        Movie movie{context.Get(), buffer.Get(), &view};
        // Startup display, main menu and pre-character loading stay native.
        display(&movie);
        send("Main Menu", true);
        send("Loading Menu", true);
        display(&movie);
        CHECK(player->frames == 0 && draws == 2);
        send("Loading Menu", false);
        notifySKSE(se::preLoadGame);
        display(&movie);
        CHECK(player->frames == 0 && draws == 3);
        CHECK(view.rendered == "default" && !view.releases);
        send("Loading Menu", true);
        draws = 0;
        view.alpha = 0;
        display(&movie);
        CHECK(player->lastFader == Player::Fader::transparent && view.alpha == 0);
        view.alpha = 100;
        CHECK(player->frames == 1 && draws == 1);
        CHECK(view.rendered == (player->current.stem() == "001" ? "한글 & 문구" : "다른 설명"));
        CHECK(view.visible == view.rendered && view.invokes == 1 && !view.sets && view.releases == 3);
        CHECK(player->verified == 1 && player->writes == 1);
        const auto rngAfterDraw = player->tipRandom;
        checkPixels(device.Get(), context.Get(), buffer.Get());
        first = player->current;
        send("Loading Menu", true);
        send("Loading Menu", true);
        display(&movie);
        CHECK(player->frames == 2 && player->current == first && draws == 2);
        CHECK(player->tipRandom == rngAfterDraw && view.visible == view.rendered && view.releases == 4);
        CHECK(player->verified == 2 && player->writes == 1 && view.invokes == 1);
        CHECK(player->lastFader == Player::Fader::active);
        view.visible = "new game hint"; // the menu rotated its text between frames
        // With no upscaler present, never choose an unrelated same-size target.
        D3D11_TEXTURE2D_DESC d{};
        buffer->GetDesc(&d);
        d.Width = player->background.source.width;
        d.Height = player->background.source.height;
        d.BindFlags = D3D11_BIND_RENDER_TARGET;
        d.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> ui;
        ComPtr<ID3D11RenderTargetView> rtv;
        CHECK(SUCCEEDED(device->CreateTexture2D(&d, nullptr, &ui)));
        CHECK(SUCCEEDED(device->CreateRenderTargetView(ui.Get(), nullptr, &rtv)));
        context->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
        movie.target = buffer.Get();
        view.shown = false;
        display(&movie);
        CHECK(player->lastFader == Player::Fader::hidden && !view.shown);
        view.shown = true;
        CHECK(player->previous.width == describe(buffer.Get()).width);
        CHECK(view.rendered == player->selectedTip && player->writes == 2 && view.invokes == 2);
        checkPixels(device.Get(), context.Get(), buffer.Get());
        // A scaled draw into a bound target must preserve the game's pipeline.
        rtv.Reset();
        CHECK(SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, &rtv)));
        context->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        movie.target = buffer.Get();
        display(&movie);
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        context->IAGetPrimitiveTopology(&topology);
        CHECK(topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        ComPtr<ID3D11RenderTargetView> after;
        context->OMGetRenderTargets(1, &after, nullptr);
        CHECK(after.Get() == rtv.Get());
        checkPixels(device.Get(), context.Get(), buffer.Get());
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }
    wait();
    send("Loading Menu", false);
    CHECK(!player->open && !player->frames && !player->writes && player->sequence == 3);
    notifySKSE(se::postLoadGame, reinterpret_cast<void*>(1));
    CHECK(SUCCEEDED(chain->ResizeBuffers(2, 1280, 720, DXGI_FORMAT_UNKNOWN, 0)));
    player->tips.entries[1].chance = player->tips.entries[100].chance = 0;
    Movie textOnly{nullptr, nullptr, &view};
    send("Loading Menu", true);
    display(&textOnly);
    CHECK(view.rendered == "new game hint" && !player->writes && !player->verified);
    view.visible = "default";
    CHECK(player->frames == 1 && first != player->current && player->previous.width == 1280);
    CHECK(draws == 5);
    wait();
    send("Loading Menu", false);
    // Use dummy save/co-save files only. Feed paths as SKSE notifications.
    for (const char* path : {"build/test-data-1000/sentinel.ess", "build/test-data-1000/sentinel.skse"}) {
        std::ofstream(path, std::ios::binary) << "untouched";
        auto stamp = fs::last_write_time(path);
        notifySKSE(4, const_cast<char*>(path));
        notifySKSE(5, const_cast<char*>(path));
        notifySKSE(se::preLoadGame, const_cast<char*>(path));
        notifySKSE(se::postLoadGame);
        std::string data;
        std::ifstream(path, std::ios::binary) >> data;
        CHECK(data == "untouched" && fs::last_write_time(path) == stamp && !player->inSession);
    }
    send("Loading Menu", true);
    display(nullptr);
    CHECK(!player->frames);
    send("Loading Menu", false);
    notifySKSE(se::newGame);
    CHECK(player->inSession);
    send("Main Menu", true);
    CHECK(!player->inSession);

    // Force the selected slot to be animated. Test the background worker, timer,
    // dynamic GPU updates, cancellation, and restart from frame zero.
    player->tips.entries[17].speed = 200;
    player->pending = decode(fs::absolute(L"build/test-data-1000/gif/017.GIF"), player->background.source, true);
    player->files.clear();
    notifySKSE(se::preLoadGame);
    send("Loading Menu", true);
    ComPtr<ID3D11Texture2D> resized;
    CHECK(SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&resized))));
    Movie animated{context.Get(), resized.Get(), &view};
    view.ready = false;
    display(&animated);
    CHECK(view.rendered == "default" && !player->verified);
    checkPixels(device.Get(), context.Get(), resized.Get(), false);
    view.ready = true;
    CHECK(player->gifSpeed == 200 && player->gifStart.delayMs == 80 && player->background.content.width == 2);
    CHECK(!player->layout.fit && player->layout.position == 5 && player->layout.right == 80);
    CHECK(player->animation.poll(0).pixels.empty());
    Image next;
    for (int i = 0; i < 200 && next.pixels.empty(); ++i) {
        Sleep(5);
        next = player->animation.poll(GetTickCount64(),player->gifSpeed);
    }
    CHECK(next.delayMs == 50 && player->background.update(next));
    display(&animated);
    CHECK(view.rendered == "GIF 설명" && view.visible == view.rendered && player->verified == 1);
    checkPixels(device.Get(), context.Get(), resized.Get(), false);
    CHECK(player->frames == 2);
    send("Loading Menu", false);
    CHECK(player->animation.poll(UINT64_MAX).pixels.empty());
    send("Loading Menu", true);
    display(nullptr);
    CHECK(player->frames == 1 && player->animation.poll(0).pixels.empty());
    send("Loading Menu", false);
    for (int i = 0; i < 4; ++i) {
        view.ready = (i % 2 == 0);
        send("Loading Menu", true);
        display(&animated);
        display(&animated);
        CHECK(player->verified == (view.ready ? 2u : 0u));
        if (view.ready) CHECK(view.rendered == "GIF 설명" && player->writes == 1);
        checkPixels(device.Get(), context.Get(), resized.Get(), false);
        send("Loading Menu", false);
    }
    {
        view.supportsMethod = false;
        view.visible = "fresh";
        view.ready = true;
        player->background.canScale = false;
        // Simulate a direct-copy only device.
        auto& bg = player->background;
        bg.source = describe(resized.Get());
        CHECK(bg.upload(decode(first, bg.source)));
        player->gifStart = {};
        send("Loading Menu", true);
        display(&animated);
        CHECK(view.sets == 1 && player->writes == 1 && view.rendered == "GIF 설명");
        send("Loading Menu", false);
        view.visible = "externally updated";
        player->tips.entries[17].chance = 0;
        send("Loading Menu", true);
        display(&animated);
        CHECK(view.sets == 1 && view.rendered == "externally updated");
        send("Loading Menu", false);
        auto nextSettings = std::make_shared<Library>();
        nextSettings->files.push_back(first);
        auto& entry = nextSettings->tips.entries[std::stoi(first.stem().wstring())];
        entry.lines = {"edited"};
        entry.chance = 100;
        entry.layout = {false,0,50,20,0,0,200};
        player->edits.store(nextSettings);
        send("Loading Menu",true);
        display(&animated);
        CHECK(view.rendered=="edited" && player->current==first && !player->edits.load());
        CHECK(!player->layout.fit && player->layout.left==50);
        send("Loading Menu",false);
    }
}
}


void checkMenuLocator(const se::Addresses& r) {
    // Synthetic mapped image. No machine code is executed and no game assets are needed.
    std::vector<std::byte> map(0x3400000);
    const uintptr_t base = 0x140000000;
    auto put = [&](size_t offset,auto value) { std::memcpy(map.data()+offset,&value,sizeof(value)); };
    IMAGE_DOS_HEADER dos{};
    dos.e_magic = IMAGE_DOS_SIGNATURE;
    dos.e_lfanew = 0x100;
    put(0,dos);
    IMAGE_NT_HEADERS64 nt{};
    nt.Signature = IMAGE_NT_SIGNATURE;
    nt.FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt.FileHeader.NumberOfSections = 3;
    nt.FileHeader.SizeOfOptionalHeader = sizeof(nt.OptionalHeader);
    nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt.OptionalHeader.SizeOfImage = UINT(map.size());
    put(0x100,nt);
    auto section = [&](int index,const char* name,unsigned rva,unsigned size) {
        IMAGE_SECTION_HEADER h{};
        std::memcpy(h.Name,name,std::strlen(name));
        h.VirtualAddress=rva;
        h.Misc.VirtualSize=size;
        put(0x100+sizeof(nt)+index*sizeof(h),h);
    };
    section(0,".text",0x1000,0x10ff000);
    section(1,".rdata",0x1100000,0x1000);
    section(2,".data",0x1200000,0x2200000);
    std::memcpy(map.data()+r.menuType+16,".?AVLoadingMenu@@",18);
    const unsigned col=0x1100100, vt=0x1100300;
    put(col,1u);
    put(col+12,r.menuType);
    put(col+16,col+32);
    put(col+20,col);
    put(vt-8,base+col);
    for (int i=0;i<9;++i) put(vt+8*i,base+0x2000+32*i);
    se::RuntimeImage image{map,base};
    CHECK(image.table(r)==vt);
    CHECK(!image.table(r.game==se::runtime ? se::ae1170 : se::se97));
    put(col+20,col+4);
    CHECK(!image.table(r));
    put(col+20,col);
    std::memcpy(map.data()+vt+0x100-8,map.data()+vt-8,80);
    CHECK(!image.table(r));
}

void inspectGame(const wchar_t* path) {
    // Map only for inspection: no loader entry point, no game writes.
    HANDLE file = CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    CHECK(file!=INVALID_HANDLE_VALUE);
    HANDLE mapping = CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    CHECK(mapping);
    auto start = static_cast<const std::byte*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
    CHECK(start);
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(start);
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(start+dos->e_lfanew);
    se::RuntimeImage image{{start,nt->OptionalHeader.SizeOfImage},nt->OptionalHeader.ImageBase};
    auto seTable=image.table(se::se97), aeTable=image.table(se::ae1170);
    CHECK((seTable==0x16B5038 && !aeTable) || (!seTable && aeTable));
    std::printf("PASS: LoadingMenu table in %s at RVA 0x%X; opposite runtime rejected\n",
                seTable ? "1.5.97" : "1.6.1170",seTable ? seTable : aeTable);
    UnmapViewOfFile(start);
    CloseHandle(mapping);
    CloseHandle(file);
}

int wmain(int argc, wchar_t** argv) {
    if (argc==3 && !wcscmp(argv[1],L"runtime")) {
        inspectGame(argv[2]);
        return 0;
    }
    if (argc == 3 && !wcscmp(argv[1], L"preview")) {
        ComPtr<ID3D11Device> device;
        CHECK(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
              D3D11_SDK_VERSION,&device,nullptr,nullptr)));
        static Editor editor;
        static Updates channel;
        editor.options.folder = fs::path(argv[2]) / "Images";
        editor.options.tooltipFile = fs::path(argv[2]) / "Tooltips.xml";
        editor.screen = {2560,1440,DXGI_FORMAT_R8G8B8A8_UNORM};
        editor.preview.device = device;
        editor.updates = &channel;
        auto original = EditorFile::read(editor.options.tooltipFile);
        editor.refresh(false);
        CHECK(editor.xml.writable && !editor.files.empty());
        for (int i=0; i<int(editor.files.size()); ++i) {
            if (i) editor.select(i);
            auto& p = editor.preview;
            CHECK(p.resource);
            if (p.animated) {
                Image next;
                for (int j=0; j<500 && next.pixels.empty(); ++j) {
                    Sleep(5);
                    next = p.animation.poll(UINT64_MAX);
                }
                CHECK(!next.pixels.empty() && next.target == p.size);
            }
            std::printf("PASS: preview %03d %ux%u animated=%d, %zu tips\n",editor.slot,
                        p.size.width,p.size.height,p.animated,editor.draft.lines.size());
        }
        editor.preview.clear();
        CHECK(!channel.load() && original == EditorFile::read(editor.options.tooltipFile));
        return 0;
    }
    if ((argc == 3 || argc == 4) && !wcscmp(argv[1], L"image")) {
        checkRenderer(Options{}, argv[2], argc == 4 ? argv[3] : L"");
        return 0;
    }
    CHECK(argc == 2);
    checkUnified();
    checkExports();
    checkMenuLocator(se::se97);
    checkMenuLocator(se::ae1170);
    if (!wcscmp(argv[1], L"random")) {
        auto opt = checkImages(true);
        auto data = fs::absolute(L"build/test-data-1000");
        auto ini = data / "SKSE/Plugins/PNGLoadingScreen.ini";
        for (const char* value : {"-1", "101", "abc", "80%"}) {
            std::ofstream(ini) << "[General]\nMinimizeRendering=RANDOM\nCustomScreenChance=" << value;
            bool rejected = false;
            try { readOptions(data); } catch (const std::runtime_error&) { rejected = true; }
            CHECK(rejected);
        }
        std::ofstream(ini) << "[General]\nMinimizeRendering=Random\nCustomScreenChance=37\n";
        auto parsed = readOptions(data);
        CHECK(parsed.rendering == Rendering::random && parsed.customScreenChance == 37);
        auto defaults = readOptions(fs::absolute(L"package"));
        CHECK(defaults.rendering == Rendering::random && defaults.customScreenChance == 50);
        opt.rendering = defaults.rendering;
        opt.customScreenChance = defaults.customScreenChance;
        checkRenderer(opt);
        return 0;
    }
    auto options = checkImages(wcscmp(argv[1], L"off") != 0);
    if (!wcscmp(argv[1], L"proxy")) {
        options.rendering = Rendering::full;
        options.output = Output::qhd;
        options.folder = fs::absolute(L"build/test-data-1000/proxy");
        fs::create_directories(options.folder);
        gifFixture(options.folder/"017.gif");
        checkRenderer(options,{},{},true);
        return 0;
    }
    if (!wcscmp(argv[1], L"on")) checkCapacity(fs::absolute(L"build/test-data-1000/all"));
    if (!wcscmp(argv[1], L"legacy")) {
        auto data = fs::absolute(L"build/test-data-1000");
        std::ofstream(data / "SKSE/Plugins/PNGLoadingScreen.ini", std::ios::app) << "TooltipRenderer=OVERLAY\n";
        options = readOptions(data);
    }
    checkRenderer(options);
    std::printf("PASS: SKSE, character gate, save sentinels, PNG/GIF playback, WARP, UI, resize, minimize=%ls\n", argv[1]);
}
