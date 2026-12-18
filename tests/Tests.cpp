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
    gifFixture(dir / "101.gif");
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
        <Image id="017"><Tip>GIF 설명</Tip></Image>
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
    static bool get(void* ptr, se::MovieValue* value, const char* path) {
        auto view = static_cast<MovieView*>(ptr);
        if (!view->ready || std::strcmp(path, "_root.Menu_mc.LoadingTextFader.LoadingText.textField.htmlText")) return false;
        value->type = 0x44;
        value->owner = view;
        value->object = view;
        return true;
    }
    static bool set(void* ptr, const char* path, const se::MovieValue* value, se::u32 flags) {
        auto view = static_cast<MovieView*>(ptr);
        CHECK(flags == 0);
        if (value->type == 4) {
            CHECK(!std::strcmp(path, "_root.Menu_mc.LoadingTextFader.LoadingText.textField.text"));
            view->visible = value->string;
        } else {
            CHECK(value->type == 0x44 && std::strstr(path, ".htmlText"));
            view->visible = "default";
        }
        return true;
    }
    static void release(void* ptr, se::MovieValue*, void* object) {
        CHECK(ptr == object);
        ++static_cast<MovieView*>(ptr)->releases;
    }
};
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
    CHECK(query(&api, &info) && load(&api) && info.infoVersion == 1 && info.version == 0x600);
    api.game = 0x01064920;
    CHECK(!query(&api, &info) && !load(&api));
    api.game = se::runtime;
    api.isEditor = 1;
    CHECK(!query(&api, &info) && !load(&api));
    FreeLibrary(dll);
}

Options checkImages(bool minimize) {
    auto data = fs::absolute(L"build/test-data");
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
    CHECK(opt.enabled && opt.rendering == (minimize ? Rendering::minimize : Rendering::full) && opt.directory() == folder);
    auto file = folder / L"001.PNG";
    fixture(file);
    fixture(folder / "100.png");
    for (auto name : {"1.png", "01.png", "0011.png", "000.png", "101.png", "999.png",
                      "0a1.png", "003.png.jpg", "fake.jpg", "sub/005.png"}) fixture(folder / name);
    std::ofstream(folder / "047.png") << "invalid";
    const auto files = findImages(folder);
    CHECK(files.size() == 3 && files.front() == file && files.back().filename() == "100.png");
    CHECK(findImages(folder / "missing").empty());
    auto all = data / "all";
    fs::create_directories(all);
    for (int i = 0; i <= 101; ++i) {
        char name[16];
        std::snprintf(name, sizeof name, "%03d.png", i);
        fixture(all / name);
    }
    CHECK(findImages(all).size() == 100);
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
                 bool overlay, bool png = true, bool fixtureImage = true) {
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
    CHECK(overlay ? bright > 30 : bright == 0);
    std::printf("Caption readback %ux%u: %u bright pixels\n", read.Width, read.Height, bright);
    context->Unmap(staging.Get(), 0);
}

void checkRenderer(Options opt, const fs::path& realPNG = {}, const fs::path& xml = {}) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
          D3D11_SDK_VERSION, &device, nullptr, &context)));
    ComPtr<IDXGIFactory2> factory;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = opt.qhd ? 1706 : 1920;
    desc.Height = opt.qhd ? 960 : 1080;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    ComPtr<IDXGISwapChain1> chain;
    CHECK(SUCCEEDED(factory->CreateSwapChainForComposition(device.Get(), &desc, nullptr, &chain)));
    if (!realPNG.empty()) {
        Background bg;
        CHECK(bg.initialize(chain.Get(), true));
        CHECK(bg.upload(decode(realPNG, bg.source)));
        auto surface = bg.destination();
        CHECK(bg.paint(surface));
        CHECK(surface.size.width == 1706 && surface.size.height == 960);
        if (!xml.empty()) {
            Tooltips tips;
            CHECK(tips.load(xml));
            int slot = std::stoi(realPNG.stem().wstring());
            CHECK(slot > 0 && slot <= 100 && !tips.entries[slot].lines.empty());
            D3D11_TEXTURE2D_DESC d{};
            surface.buffer->GetDesc(&d);
            d.Width = 2560;
            d.Height = 1440;
            d.BindFlags = D3D11_BIND_RENDER_TARGET;
            d.MiscFlags = 0;
            ComPtr<ID3D11Texture2D> ui;
            ComPtr<ID3D11RenderTargetView> view;
            CHECK(SUCCEEDED(device->CreateTexture2D(&d, nullptr, &ui)));
            CHECK(SUCCEEDED(device->CreateRenderTargetView(ui.Get(), nullptr, &view)));
            context->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
            MovieView hidden{};
            Movie movie{context.Get(), ui.Get(), &hidden};
            TooltipOverlay overlay;
            for (auto& line : tips.entries[slot].lines) {
                auto output = bg.destination();
                CHECK(output.bound && bg.paint(output));
                auto commands = overlay.record(bg, output, line.c_str());
                CHECK(commands);
                vanilla(&movie);
                context->ExecuteCommandList(commands.Get(), TRUE);
                checkPixels(device.Get(), context.Get(), ui.Get(), true, false, false);
            }
            context->OMSetRenderTargets(0, nullptr, nullptr);
            std::printf("PASS: slot %03d, %zu XML captions on QHD output\n", slot, tips.entries[slot].lines.size());
        }
        bg.canScale = false;
        bg.source = surface.size;
        CHECK(bg.upload(decode(realPNG, bg.source)));
        CHECK(bg.paint(bg.destination()));
        std::puts("PASS: user PNG, QHD to 1706x960, GPU scaling and direct-copy fallback");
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
        return activate(chain.Get(), options, &draws, subscribe, &screens, table, vanilla);
    };
    auto invalid = opt;
    invalid.enabled = false;
    CHECK(!start(invalid));
    invalid = opt;
    invalid.folder /= L"invalid";
    fs::create_directories(invalid.directory());
    std::ofstream(invalid.directory() / "073.png") << "invalid";
    CHECK(!start(invalid) && !sink && nif.model);
    CHECK(start(opt) && sink && (nif.model == nullptr) == minimize);
    auto display = reinterpret_cast<Display>(table[6]);
    auto player = active.load();
    player->releaseValue = MovieView::release;
    void* methods[18]{};
    methods[16] = reinterpret_cast<void*>(MovieView::set);
    methods[17] = reinterpret_cast<void*>(MovieView::get);
    MovieView view{methods};
    CHECK(slots[8] == originalPresent && slots[13] == originalResize);
    CHECK(player->background.source.width == (opt.qhd ? 2560u : 1920u));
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
                CHECK(view.visible == "default");
            }
            CHECK(draws == before + 3 && nif.model == &draws);
            if (choose) {
                ++custom;
                CHECK(player->frames == 3 && view.rendered != "default");
                CHECK(prior.empty() || prior != player->current);
                prior = player->current;
                checkPixels(device.Get(), context.Get(), buffer.Get(), opt.tooltipOverlay);
                wait();
            } else {
                ++native;
                CHECK(!player->frames && !player->submissions && view.rendered == "default" && !player->selectedTip);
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
        display(&movie);
        CHECK(player->frames == 1 && draws == 1);
        CHECK(view.rendered == (opt.tooltipOverlay ? " " :
                                player->current.stem() == "001" ? "한글 & 문구" : "다른 설명"));
        CHECK(player->submissions == (opt.tooltipOverlay ? 1u : 0u));
        CHECK(view.visible == "default" && view.releases == 1);
        const auto rngAfterDraw = player->tipRandom;
        checkPixels(device.Get(), context.Get(), buffer.Get(), opt.tooltipOverlay);
        first = player->current;
        send("Loading Menu", true);
        send("Loading Menu", true);
        display(&movie);
        CHECK(player->frames == 2 && player->current == first && draws == 2);
        CHECK(player->tipRandom == rngAfterDraw && view.visible == "default" && view.releases == 2);
        // Simulate an upscaler drawing the UI on a separate output-sized surface.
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
        movie.target = ui.Get();
        display(&movie);
        CHECK(player->previous.width == d.Width);
        checkPixels(device.Get(), context.Get(), ui.Get(), opt.tooltipOverlay);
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
        checkPixels(device.Get(), context.Get(), buffer.Get(), opt.tooltipOverlay);
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }
    wait();
    send("Loading Menu", false);
    CHECK(!player->open && !player->frames && !player->submissions && player->sequence == 3);
    notifySKSE(se::postLoadGame, reinterpret_cast<void*>(1));
    CHECK(SUCCEEDED(chain->ResizeBuffers(2, 1280, 720, DXGI_FORMAT_UNKNOWN, 0)));
    player->tips.entries[1].chance = player->tips.entries[100].chance = 0;
    Movie textOnly{nullptr, nullptr, &view};
    send("Loading Menu", true);
    display(&textOnly);
    CHECK(view.rendered == "default" && view.releases == 4 && !player->submissions);
    CHECK(player->frames == 1 && first != player->current && player->previous.width == 1280);
    CHECK(draws == 5);
    wait();
    send("Loading Menu", false);
    // Use dummy save/co-save files only. Feed paths as SKSE notifications.
    for (const char* path : {"build/test-data/sentinel.ess", "build/test-data/sentinel.skse"}) {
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
    player->pending = decode(fs::absolute(L"build/test-data/gif/017.GIF"), player->background.source, true);
    player->files.clear();
    notifySKSE(se::preLoadGame);
    send("Loading Menu", true);
    ComPtr<ID3D11Texture2D> resized;
    CHECK(SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&resized))));
    Movie animated{context.Get(), resized.Get(), &view};
    view.ready = false;
    display(&animated);
    CHECK(view.rendered == "default" && player->tipReported == opt.tooltipOverlay);
    checkPixels(device.Get(), context.Get(), resized.Get(), opt.tooltipOverlay, false);
    view.ready = true;
    CHECK(player->gifStart.delayMs == 80 && player->background.content.width == 2);
    CHECK(player->animation.poll(0).pixels.empty());
    Image next;
    for (int i = 0; i < 200 && next.pixels.empty(); ++i) {
        Sleep(5);
        next = player->animation.poll(GetTickCount64());
    }
    CHECK(next.delayMs == 50 && player->background.update(next));
    display(&animated);
    CHECK(view.rendered == (opt.tooltipOverlay ? " " : "GIF 설명") && view.visible == "default" && player->tipReported);
    checkPixels(device.Get(), context.Get(), resized.Get(), opt.tooltipOverlay, false);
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
        CHECK(player->submissions == (opt.tooltipOverlay ? 2u : 0u));
        checkPixels(device.Get(), context.Get(), resized.Get(), opt.tooltipOverlay, false);
        send("Loading Menu", false);
    }
    if (opt.tooltipOverlay) {
        view.ready = true;
        player->background.canScale = false;
        // Simulate a direct-copy only device.
        auto& bg = player->background;
        bg.source = describe(resized.Get());
        CHECK(bg.upload(decode(first, bg.source)));
        player->gifStart = {};
        send("Loading Menu", true);
        display(&animated);
        CHECK(player->overlayFailed && !player->submissions && view.rendered == "GIF 설명");
        send("Loading Menu", false);
    }
}
}

int wmain(int argc, wchar_t** argv) {
    if ((argc == 3 || argc == 4) && !wcscmp(argv[1], L"image")) {
        checkRenderer(Options{}, argv[2], argc == 4 ? argv[3] : L"");
        return 0;
    }
    CHECK(argc == 2);
    checkExports();
    if (!wcscmp(argv[1], L"random")) {
        auto opt = checkImages(true);
        auto data = fs::absolute(L"build/test-data");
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
    CHECK(options.tooltipOverlay);
    if (!wcscmp(argv[1], L"native")) {
        auto data = fs::absolute(L"build/test-data");
        std::ofstream(data / "SKSE/Plugins/PNGLoadingScreen.ini", std::ios::app) << "TooltipRenderer=nAtIvE\n";
        options = readOptions(data);
        CHECK(!options.tooltipOverlay);
    }
    checkRenderer(options);
    std::printf("PASS: SKSE, character gate, save sentinels, PNG/GIF playback, WARP, UI, resize, minimize=%ls\n", argv[1]);
}
