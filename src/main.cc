// Equal Earth Atlas — entry point.
//
//   interactive_map                                windowed (Wayland)
//   interactive_map --headless --select FRA,DEU
//                    --out map.ppm                 render one frame, no window
//
// --headless uses the engine's HeadlessSurfaceProvider, so it renders through
// the same swapchain, shaders and draw calls as the window. Verification is
// done this way (see PLAN.md); windows are only opened for interaction checks.

#include "wayland_display.hh"
#include "wayland_platform.hh"
#include "wayland_window.hh"

#include "app.hh"
#include "canvas.hh"
#include "text_atlas.hh"
#include "font_assets.hh"
#include "frame_scheduler.hh"
#include "text_canvas.hh"
#include "data.hh"
#include "headless.hh"
#include "image_io.hh"
#include "input.hh"
#include "keys.hh"
#include "raster_font.hh"
#include "renderer.hh"
#include "ui.hh"
#include "world.hh"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

namespace {

constexpr const char* kGeometryPath = "data/ne_110m_admin_0_countries.geojson";
constexpr const char* kFontPath     = "fonts/InterVariable.ttf";

const Color kBackground { 1.00f, 1.00f, 1.00f, 1.0f };
const Color kLandFill   { 0.851f, 0.867f, 0.890f, 1.0f };  // #d9dde3
const Color kInk        { 0.106f, 0.106f, 0.106f, 1.0f };  // #1b1b1b

// Selection colours, same values the M3 probe checks.
const Color kFillA   { 0.949f, 0.714f, 0.294f, 1.0f };  // #f2b64b
const Color kFillB   { 0.435f, 0.624f, 0.847f, 1.0f };  // #6f9fd8
const Color kEdgeA   { 0.659f, 0.416f, 0.000f, 1.0f };  // #a86a00
const Color kEdgeB   { 0.184f, 0.373f, 0.620f, 1.0f };  // #2f5f9e
const Color kHover   { 0.106f, 0.106f, 0.106f, 1.0f };

struct Args {
    bool headless = false;
    bool svgView = false;       // exact 1224×792 calibration
    bool noUi = false;
    std::string out = "map.ppm";
    std::string select;
    int bench = 0;
    bool benchMove = false;     // change the view every frame (re-project)
    uint32_t width = 1280;
    uint32_t height = 800;
};

bool parse_size(const char* s, uint32_t& w, uint32_t& h) {
    unsigned a = 0, b = 0;
    if (std::sscanf(s, "%ux%u", &a, &b) != 2 || a < 16 || b < 16) return false;
    w = a; h = b;
    return true;
}

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--headless")) a.headless = true;
        else if (!std::strcmp(argv[i], "--svg-view")) a.svgView = true;
        else if (!std::strcmp(argv[i], "--no-ui")) a.noUi = true;
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) a.out = argv[++i];
        else if (!std::strcmp(argv[i], "--select") && i + 1 < argc) a.select = argv[++i];
        else if (!std::strcmp(argv[i], "--bench-move")) a.benchMove = true;
        else if (!std::strcmp(argv[i], "--bench") && i + 1 < argc)
            a.bench = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--size") && i + 1 < argc) {
            if (!parse_size(argv[++i], a.width, a.height)) {
                std::fprintf(stderr, "interactive_map: bad --size (want WxH)\n");
                std::exit(2);
            }
        } else {
            std::fprintf(stderr,
                "usage: interactive_map [--headless] [--no-ui] [--out FILE.ppm] "
                "[--size WxH] [--select FRA,DEU] [--svg-view] [--bench N [--bench-move]]\n");
            std::exit(2);
        }
    }
    return a;
}

bool load_world(AssetReader& assets, World& world) {
    std::vector<uint8_t> bytes;
    if (!assets.read(kGeometryPath, bytes) || bytes.empty()) {
        std::fprintf(stderr, "interactive_map: cannot read assets/%s\n", kGeometryPath);
        return false;
    }
    std::string error;
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = world.loadGeoJSON(
        std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()),
        error);
    const auto t1 = std::chrono::steady_clock::now();
    if (!ok) {
        std::fprintf(stderr, "interactive_map: %s\n", error.c_str());
        return false;
    }
    std::printf("world: %zu countries, %zu rings, %zu vertices "
                "(skipped %zu, antimeridian %zu) in %.1f ms\n",
                world.countries.size(), world.ringCount, world.vertexCount,
                world.skippedRings, world.antimeridianRings,
                std::chrono::duration<double, std::milli>(t1 - t0).count());
    return true;
}

bool load_data(AssetReader& assets, const World& world, DataSet& data) {
    std::string error;
    const auto t0 = std::chrono::steady_clock::now();
    if (!data.load(assets, world, error)) {
        std::fprintf(stderr, "interactive_map: data: %s\n", error.c_str());
        return false;
    }
    const auto t1 = std::chrono::steady_clock::now();
    int lo = 1 << 30, hi = 0;
    for (int n : data.coverage) { lo = std::min(lo, n); hi = std::max(hi, n); }
    std::printf("data: %zu indicators, coverage %d..%d of %zu, "
                "%d NE fallbacks in %d countries, API %s, in %.0f ms\n",
                data.indicators.size(), lo, hi, world.countries.size(),
                data.neFallbacks, data.neCountries, data.lastUpdated.c_str(),
                std::chrono::duration<double, std::milli>(t1 - t0).count());
    return true;
}

void parse_select(const std::string& spec, const World& world, int& a, int& b) {
    std::size_t start = 0;
    int slot = 0;
    while (start <= spec.size() && slot < 2) {
        const std::size_t comma = spec.find(',', start);
        std::string code = spec.substr(start, comma == std::string::npos
                                              ? std::string::npos : comma - start);
        while (!code.empty() && code.front() == ' ') code.erase(code.begin());
        while (!code.empty() && code.back() == ' ') code.pop_back();
        for (char& ch : code) ch = char(std::toupper(static_cast<unsigned char>(ch)));
        if (!code.empty()) {
            for (std::size_t i = 0; i < world.countries.size(); ++i) {
                if (world.countries[i].iso3 == code) {
                    (slot == 0 ? a : b) = int(i);
                    ++slot;
                    break;
                }
            }
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
}

struct MapFrame {
    std::vector<float> curves;
    std::vector<float> front;
    std::vector<float> text;
};

struct UiState {
    Camera camera;
    ScreenWorld projected;
    View projectedView{0.0f, 0.0f, 0.0f};
    bool haveProjection = false;
    std::vector<float> borderCache;

    int hover = -1;
    int a = -1;
    int b = -1;
    bool ctrl = false;
    bool dirty = true;

    uint32_t winW = 0, winH = 0;
    float mouseX = 0, mouseY = 0;
    float panelScroll = 0.0f;

    std::string toast;
    std::chrono::steady_clock::time_point toastUntil;
};

void refresh_projection(const World& world, UiState& ui, uint32_t w, uint32_t h) {
    const View view = ui.camera.view();
    if (ui.haveProjection &&
        view.scale == ui.projectedView.scale &&
        view.ox == ui.projectedView.ox &&
        view.oy == ui.projectedView.oy) return;

    project_world(world, view, ui.projected);
    ui.projectedView = view;
    ui.haveProjection = true;
    ui.dirty = true;

    // The 10k border capsules are camera-dependent; rebuild them only when the
    // camera moves, then copy the cached buffer into each frame.
    ui.borderCache.clear();
    Canvas bc(ui.borderCache, w, h, 0, 0, 0, 0);
    bc.useFrontShapes(&ui.borderCache);
    draw_borders(bc, ui.projected, 0.7f, kInk);
    bc.useFrontShapes(nullptr);
}

void draw_interactive(Renderer& renderer, const World& world, const DataSet& data,
                      RasterFont& font, UiState& ui, MapFrame& frame,
                      bool showUi) {
    const uint32_t w = renderer.width(), h = renderer.height();
    refresh_projection(world, ui, w, h);

    frame.curves.clear();
    frame.front.clear();
    frame.text.clear();

    Canvas canvas(frame.curves, w, h, 0, 0, 0, 0);
    TextCanvas::of(canvas).useTextAtlas(&font, &frame.text);
    canvas.clear(kBackground);
    draw_fills_select(canvas, ui.projected, ui.a, ui.b,
                      kLandFill, kFillA, kFillB);

    frame.front = ui.borderCache;
    Canvas hl(frame.front, w, h, 0, 0, 0, 0);
    hl.useFrontShapes(&frame.front);
    if (ui.hover >= 0 && ui.hover != ui.a && ui.hover != ui.b)
        stroke_country(hl, ui.projected.countries[std::size_t(ui.hover)],
                       2.0f, kHover);
    if (ui.a >= 0)
        stroke_country(hl, ui.projected.countries[std::size_t(ui.a)],
                       2.6f, kEdgeA);
    if (ui.b >= 0)
        stroke_country(hl, ui.projected.countries[std::size_t(ui.b)],
                       2.6f, kEdgeB);

    if (showUi) {
        Canvas uiCanvas(frame.front, w, h, 0, 0, 0, 0);
        uiCanvas.useFrontShapes(&frame.front);
        TextCanvas::of(uiCanvas).useTextAtlas(&font, &frame.text);
        UiDraw d;
        d.world = &world;
        d.data = &data;
        d.a = ui.a;
        d.b = ui.b;
        d.hover = ui.hover;
        d.mouseX = ui.mouseX;
        d.mouseY = ui.mouseY;
        d.showTooltip = true;
        d.scroll = ui.panelScroll;
        draw_ui(uiCanvas, d, w, h);

        // Copy-selection confirmation, bottom-left over the map.
        if (!ui.toast.empty() &&
            std::chrono::steady_clock::now() < ui.toastUntil) {
            const float size = 12.0f;
            const float tw = TextCanvas::of(uiCanvas).textWidth(ui.toast, size) + 26.0f;
            uiCanvas.rect(20.0f, float(h) - 54.0f, tw, 32.0f,
                          Color{0.09f, 0.10f, 0.11f, 0.96f}, 8.0f);
            TextCanvas::of(uiCanvas).text(ui.toast, 33.0f, float(h) - 32.0f, size,
                          Color{1.0f, 1.0f, 1.0f, 1.0f});
        }
    }
    hl.useFrontShapes(nullptr);

    renderer.draw(frame.curves, 0, {}, {}, frame.text, {}, frame.front);
}

int run_headless(const Args& args, AssetReader& assets, const World& world,
                 const DataSet& data, RasterFont& font) {
    if (!headless_surface_supported()) {
        std::fprintf(stderr, "interactive_map: VK_EXT_headless_surface unavailable\n");
        return 1;
    }

    const View view = args.svgView ? svg_calibrated_view()
                                   : fit_view(args.width, args.height);
    HeadlessSurfaceProvider surface(args.width, args.height);
    Renderer renderer(surface, assets, 3);
    const bool bench = args.bench > 0;
    renderer.setPresentEnabled(bench);   // readback holds images; a bench recycles
    vce::uploadTextAtlas(renderer, font);

    UiState ui;
    ui.winW = renderer.width();
    ui.winH = renderer.height();
    parse_select(args.select, world, ui.a, ui.b);
    ui.camera.set_window(renderer.width(), renderer.height());
    if (args.svgView) ui.camera.base = view;

    MapFrame frame;
    if (bench) {
        // --bench-move changes the view every frame, like a user zooming:
        // each frame re-projects the world and rebuilds the border cache, and
        // the whole world stays on screen (the worst case for the fill pass).
        auto one_frame = [&](int i) {
            if (args.benchMove)
                ui.camera.zoom_at((i & 1) ? 1.03f : 1.0f / 1.03f,
                                  float(ui.winW) * 0.4f, float(ui.winH) * 0.5f);
            draw_interactive(renderer, world, data, font, ui, frame, !args.noUi);
        };
        for (int i = 0; i < 5; ++i) one_frame(i);   // warm-up: allocations, pipelines
        std::vector<uint8_t> sync; uint32_t sw = 0, sh = 0;
        renderer.readbackLastFrame(sync, sw, sh);   // drain the warm-up
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < args.bench; ++i) one_frame(i);
        // draw() only queues work: wait for the GPU before stopping the clock.
        renderer.readbackLastFrame(sync, sw, sh);
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count()
                        / double(args.bench);
        std::printf("bench: %.2f ms/frame, %.1f fps (%d frames, %ux%u)\n",
                    ms, 1000.0 / ms, args.bench, renderer.width(), renderer.height());
        return 0;
    }

    draw_interactive(renderer, world, data, font, ui, frame, !args.noUi);

    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    if (!renderer.readbackLastFrame(rgba, w, h)) {
        std::fprintf(stderr, "interactive_map: readback failed\n");
        return 1;
    }
    if (!write_ppm(args.out.c_str(), rgba.data(), w, h)) {
        std::fprintf(stderr, "interactive_map: cannot write %s\n", args.out.c_str());
        return 1;
    }

    const TilePressure tp = tile_pressure(frame.curves, w, h);
    std::printf("render: %ux%u -> %s\n", w, h, args.out.c_str());
    std::printf("fill: %u winding records, max %u/tile, %u tile(s) over 1024\n",
                tp.windingRecords, tp.maxCurves, tp.overLimitTiles);
    std::printf("sdf:  %u shape records, max %u/tile, %u tile(s) over 256\n",
                tp.sdfRecords, tp.maxSdf, tp.overLimitSdfTiles);
    return (tp.overLimitTiles == 0 && tp.overLimitSdfTiles == 0) ? 0 : 3;
}

struct AppInput : InputSink {
    UiState* ui = nullptr;
    const World* world = nullptr;
    WaylandDisplay* display = nullptr;
    WaylandWindow* window = nullptr;
    bool quit = false;
    bool leftDown = false;
    bool dragging = false;
    float lastX = 0, lastY = 0, downX = 0, downY = 0;

    float pointer_scale() const {
        return window ? float(window->buffer_scale()) : 1.0f;
    }

    // Wayland reports logical surface coordinates; all of UiState, the camera
    // and the Canvas are in buffer pixels. Convert once, here, so every
    // downstream consumer shares one space.
    void to_buffer(float lx, float ly, float& x, float& y) const {
        const float s = pointer_scale();
        x = buffer_coord(lx, int32_t(s));
        y = buffer_coord(ly, int32_t(s));
    }

    void clamp_scroll() const {
        ui->panelScroll = (ui->a < 0) ? 0.0f
            : clamp_panel_scroll(ui->panelScroll, ui->winW, ui->winH,
                                 ui->b >= 0);
    }

    bool over_panel(float x, float y) const {
        return point_in_panel(x, y, ui->winW, ui->winH);
    }

    void update_hover(float x, float y) {
        const int hit = (ui->haveProjection && !over_panel(x, y))
            ? country_at(ui->projected, x, y) : -1;
        if (hit != ui->hover) { ui->hover = hit; ui->dirty = true; }
    }

    void click(float x, float y) {
        if (!ui->haveProjection || over_panel(x, y)) return;
        const int hit = country_at(ui->projected, x, y);

        if (ui->ctrl) {
            // Ctrl toggles a country out of either slot; otherwise fills the
            // first free one (A, then B).
            if (hit >= 0 && hit == ui->a)      ui->a = -1;
            else if (hit >= 0 && hit == ui->b) ui->b = -1;
            else if (hit >= 0) {
                if (ui->a < 0) ui->a = hit;
                else           ui->b = hit;
            } else {
                ui->b = -1;   // Ctrl+click on ocean clears the comparison
            }
        } else {
            ui->a = (hit == ui->a) ? -1 : hit;
            if (ui->a >= 0 && ui->a == ui->b) ui->b = -1;
        }
        // B only exists as a comparison against A; a lone B would paint a
        // country the panel cannot explain.
        if (ui->a < 0) ui->b = -1;
        clamp_scroll();
        ui->dirty = true;
    }

    void onPointer(const PointerEvent& e) override {
        float x = 0, y = 0;
        to_buffer(e.x, e.y, x, y);
        ui->mouseX = x; ui->mouseY = y;
        const float slop = 4.0f * pointer_scale();   // 4 logical px
        switch (e.action) {
            case PointerAction::Move:
            case PointerAction::Enter:
                if (leftDown) {
                    const float dx = x - lastX, dy = y - lastY;
                    if (std::fabs(x - downX) + std::fabs(y - downY) > slop)
                        dragging = true;
                    if (dragging) {
                        ui->camera.pan_by(dx, dy);
                        ui->dirty = true;
                    }
                }
                lastX = x; lastY = y;
                update_hover(x, y);
                // The tooltip is positioned at the pointer, so a move within
                // the same country still needs a frame.
                ui->dirty = true;
                break;
            case PointerAction::Leave:
                if (ui->hover != -1) { ui->hover = -1; ui->dirty = true; }
                break;
            case PointerAction::Down:
                if (e.button == 0) {
                    leftDown = true; dragging = false;
                    downX = lastX = x; downY = lastY = y;
                }
                break;
            case PointerAction::Up:
                if (e.button == 0) {
                    if (!dragging && std::fabs(x - downX) + std::fabs(y - downY) <= slop)
                        click(x, y);
                    leftDown = false; dragging = false;
                }
                break;
        }
    }

    void onWheel(const WheelEvent& e) override {
        float x = 0, y = 0;
        to_buffer(e.x, e.y, x, y);
        if (over_panel(x, y)) {
            if (e.deltaY == 0.0f || ui->a < 0) return;
            ui->panelScroll = clamp_panel_scroll(
                ui->panelScroll - e.deltaY * panel_scroll_step(),
                ui->winW, ui->winH, ui->b >= 0);
            ui->dirty = true;
            return;   // the panel consumes the wheel; never zoom the map
        }
        if (e.deltaY == 0.0f) return;
        ui->camera.zoom_at(std::pow(1.2f, e.deltaY), x, y);
        update_hover(x, y);   // the country under the cursor may change
        ui->dirty = true;
    }

    void onKey(const KeyEvent& e) override {
        if (e.keyCode == key::Control) ui->ctrl = e.down;
        if (e.down && e.keyCode == key::Escape) quit = true;
        if (e.down && e.keyCode == 0x52 /* R */) {
            ui->camera.reset();
            ui->dirty = true;
        }
        if (e.down && e.keyCode == key::C && ui->ctrl && display && world) {
            std::string cmd = "interactive_map";
            if (ui->a >= 0 || ui->b >= 0) {
                cmd += " --select ";
                if (ui->a >= 0) cmd += world->countries[std::size_t(ui->a)].iso3;
                else            cmd += world->countries[std::size_t(ui->b)].iso3;
                if (ui->a >= 0 && ui->b >= 0) {
                    cmd += ",";
                    cmd += world->countries[std::size_t(ui->b)].iso3;
                }
            }
            display->set_clipboard_text(cmd);
            ui->toast = "Copied  " + cmd;
            ui->toastUntil = std::chrono::steady_clock::now()
                           + std::chrono::milliseconds(2500);
            ui->dirty = true;
        }
    }
};

int run_window(AssetReader& assets, const World& world, const DataSet& data,
               RasterFont& font, const Args& args) {
    WaylandDisplay display;
    if (!display.valid()) {
        std::fprintf(stderr, "interactive_map: no Wayland compositor\n");
        return 1;
    }

    WaylandWindow window(display, "Equal Earth Atlas",
                         "org.minervarr.equalearth", 1280, 800);
    if (!window.valid()) {
        std::fprintf(stderr, "interactive_map: could not create window\n");
        return 1;
    }

    WaylandSurfaceProvider provider(display, window);
    UiState ui;
    parse_select(args.select, world, ui.a, ui.b);
    AppInput input;
    input.ui = &ui;
    input.world = &world;
    input.display = &display;
    input.window = &window;
    display.set_sink(window.surface(), &input);

    try {
        Renderer renderer(provider, assets, 3);
        vce::uploadTextAtlas(renderer, font);
        ui.winW = renderer.width();
        ui.winH = renderer.height();
        ui.camera.set_window(ui.winW, ui.winH);
        MapFrame frame;

        // Render on demand: a frame is drawn only after input, a resize or a
        // toast change; an idle map blocks in poll() and draws nothing. Pan
        // and zoom are applied directly by the event handlers (no easing), so
        // there is no animation to keep alive between events.
        FrameScheduler frames;
        while (!window.closed() && !input.quit) {
            int timeoutMs = -1;                       // sleep until an event
            if (ui.dirty || frames.haveWork()) {
                timeoutMs = 0;
            } else if (!ui.toast.empty()) {
                // Wake exactly when the toast expires, not before.
                const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                    ui.toastUntil - std::chrono::steady_clock::now()).count();
                timeoutMs = int(std::max<long long>(0, left)) + 1;
            }
            if (!display.dispatch(timeoutMs)) break;
            if (window.take_resized()) {
                renderer.notifyResized();
                ui.winW = renderer.width();
                ui.winH = renderer.height();
                ui.camera.set_window(ui.winW, ui.winH);
                input.clamp_scroll();
                // A buffer-scale change moves every pointer coordinate, and a
                // resize changes the layout; drop hover and any drag anchor.
                ui.hover = -1;
                input.leftDown = input.dragging = false;
                ui.dirty = true;
            }
            if (!ui.toast.empty() &&
                std::chrono::steady_clock::now() >= ui.toastUntil) {
                ui.toast.clear();
                ui.dirty = true;
            }
            if (ui.dirty) frames.requestFrame();
            if (!frames.takeFrame()) continue;
            draw_interactive(renderer, world, data, font, ui, frame, true);
            ui.dirty = false;
            // A text bake (a size not pre-baked) owes exactly one more frame.
            frames.endFrame(false, renderer.takeTextAtlasBaked());
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "interactive_map: fatal: %s\n", e.what());
        return 1;
    }
    return 0;
}

bool init_font(AssetReader& assets, RasterFont& font) {
    const auto t0 = std::chrono::steady_clock::now();
    VfeAssets fontAssets(assets);
    if (!font.open(fontAssets, kFontPath)) {
        std::fprintf(stderr, "interactive_map: cannot load font %s\n", kFontPath);
        return false;
    }
    // Latin-1 covers every ADMIN name in NE 110m and every label in the panel.
    std::vector<uint32_t> cps;
    for (uint32_t cp = 0x20; cp <= 0xFF; ++cp) cps.push_back(cp);
    const int cells = font.ensureGlyphs(cps, { 10, 11, 12, 13, 19, 22, 24 });
    const auto t1 = std::chrono::steady_clock::now();
    std::printf("font: Inter raster, %d cells, %u pages, %.0f ms\n",
                cells, font.atlasPages(),
                std::chrono::duration<double, std::milli>(t1 - t0).count());
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);

    FileAssetReader assets;
    World world;
    if (!load_world(assets, world)) return 1;

    DataSet data;
    if (!load_data(assets, world, data)) return 1;

    RasterFont font;
    if (!init_font(assets, font)) return 1;

    if (args.headless) return run_headless(args, assets, world, data, font);
    return run_window(assets, world, data, font, args);
}
