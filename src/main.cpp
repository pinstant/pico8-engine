// fake-08 on Pinstant: an engine that runs PICO-8 carts (.p8, .p8.png).
// fake-08 is by jtothebell and contributors (MIT); this file is the Pinstant
// platform layer: video, audio, input, cart data and the system overlay.
// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>

#include <pinstant/pin.h>
#include <pinstant/pin_engine.h>

#include "vm.h"
#include "PicoRam.h"
#include "Audio.h"
#include "host.h"
#include "hostVmShared.h"
#include "nibblehelpers.h"
#include "logger.h"
#include "filehelpers.h"

// ---------------------------------------------------------------- glue for the shims
extern "C" uint64_t p8c_time_us(void) { return pin_time_us(); }
extern "C" void p8c_log_text(const char *s) { pin_log("fake-08: %s", s); }

// ---------------------------------------------------------------- logger (replaces logger.cpp)
static bool g_verbose = false;
void Logger_Initialize(const char *) {}
void Logger_Exit() {}
static void log_va(const char *fmt, va_list ap) {
    if (!g_verbose) return;
    char buf[512];
    vsnprintf(buf, sizeof buf, fmt, ap);
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    if (n) pin_log("fake-08: %s", buf);
}
void Logger_LogOutput(const char *, size_t, const char *format, ...) { va_list ap; va_start(ap, format); log_va(format, ap); va_end(ap); }
void Logger_Write(const char *format, ...) { va_list ap; va_start(ap, format); log_va(format, ap); va_end(ap); }
void Logger_WriteUnformatted(const char *message) { if (g_verbose) pin_log("fake-08: %s", message); }

// ---------------------------------------------------------------- input state shared with Host
static uint8_t in_down, in_held;
static std::string g_cart_dir;

static std::string cartdata_name(const std::string &key) {
    std::string n = "cartdata-";
    for (char c : key) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        n += ok ? c : '_';
    }
    return n + ".p8d.txt";
}

// ---------------------------------------------------------------- Host (the fake-08 platform interface)
Host::Host(int, int) {}
void Host::oneTimeSetup(Audio *) {}
void Host::oneTimeCleanup() {}
void Host::setTargetFps(int) {}
void Host::changeStretch() {}
void Host::forceStretch(StretchOption) {}
InputState_t Host::scanInput() { return InputState_t{in_down, in_held, 0, 0, 0, false, std::string()}; }
bool Host::shouldQuit() { return pin_quit_requested() != 0; }
void Host::waitForTargetFps() {}
void Host::drawFrame(uint8_t *, uint8_t *, uint8_t) {}
bool Host::shouldFillAudioBuff() { return false; }
void *Host::getAudioBufferPointer() { return nullptr; }
size_t Host::getAudioBufferSize() { return 0; }
void Host::playFilledAudioBuffer() {}
bool Host::shouldRunMainLoop() { return !shouldQuit(); }
double Host::deltaTMs() { return 1000.0 / 60.0; }
std::vector<std::string> Host::listcarts() { return std::vector<std::string>(); }
std::vector<std::string> Host::listdirs() { return std::vector<std::string>(); }
std::string Host::customBiosLua() { return ""; }
std::string Host::getCartDirectory() { return g_cart_dir; }
void Host::setCartDirectory(std::string d) { g_cart_dir = d; }
void Host::overrideLogFilePrefix(const char *p) { _logFilePrefix = p; }
const char *Host::logFilePrefix() { return _logFilePrefix.c_str(); }
void Host::unpackCarts() {}
int Host::getSetting(std::string) { return 0; }
void Host::setSetting(std::string, int) {}

void Host::setUpPaletteColors() {
    static const Color base[16] = {COLOR_00, COLOR_01, COLOR_02, COLOR_03, COLOR_04, COLOR_05, COLOR_06, COLOR_07,
                                   COLOR_08, COLOR_09, COLOR_10, COLOR_11, COLOR_12, COLOR_13, COLOR_14, COLOR_15};
    static const Color alt[16] = {COLOR_128, COLOR_129, COLOR_130, COLOR_131, COLOR_132, COLOR_133, COLOR_134, COLOR_135,
                                  COLOR_136, COLOR_137, COLOR_138, COLOR_139, COLOR_140, COLOR_141, COLOR_142, COLOR_143};
    for (int i = 0; i < 144; i++) _paletteColors[i] = Color{0, 0, 0, 255};
    for (int i = 0; i < 16; i++) { _paletteColors[i] = base[i]; _paletteColors[128 + i] = alt[i]; }
}
Color *Host::GetPaletteColors() { return _paletteColors; }

// Cart data (cartdata()/dset()) lives in the game's save folder, written atomically.
std::string Host::getCartDataFileContents(std::string key) {
    size_t len = 0;
    void *d = pin_save_load(cartdata_name(key).c_str(), &len);
    if (!d) return "";
    std::string s((const char *)d, len);
    free(d);
    return s;
}
static std::string last_saved_key, last_saved;
void Host::saveCartData(std::string key, std::string contents) {
    if (key == last_saved_key && contents == last_saved) return;
    std::string name = cartdata_name(key);
    if (key != last_saved_key) {   // first save of this key this session: compare with the file
        size_t len = 0;
        void *old = pin_save_load(name.c_str(), &len);
        bool same = old && len == contents.size() && memcmp(old, contents.data(), len) == 0;
        free(old);
        last_saved_key = key; last_saved = contents;
        if (same) return;
    }
    last_saved = contents;
    int r = pin_save_write(name.c_str(), contents.data(), contents.size());
    pin_log("fake-08: cartdata '%s' saved (%u bytes, %d)", key.c_str(), (unsigned)contents.size(), r);
}
size_t Host::getFileContents(std::string fileName, char *buffer) {
    size_t len = 0;
    void *d = pin_save_load(("file-" + fileName).c_str(), &len);
    if (!d) return 0;
    memcpy(buffer, d, len);
    free(d);
    return len;
}
void Host::writeBufferToFile(std::string fileName, char *buffer, size_t length) {
    pin_save_write(("file-" + fileName).c_str(), buffer, length);
}

// ---------------------------------------------------------------- engine
static Vm *vm;
static PicoRam *memory;
static Audio *audio;
static Host *host;
static uint32_t palette[144];
static struct pin_fb fb;
static int screen_w, screen_h;

// Engine settings (pin.json "settings"; the player changes them in the
// mini-dash: Home > Engine settings). Read again whenever they change.
static int fit_screen;          // "scale": "pixel" = whole-number scale, "fit" = fill the height
static int volume = 10;         // "volume": 0..10
static void read_settings(void) {
    char v[24];
    fit_screen = pin_engine_setting_get("scale", v, sizeof v) > 0 && !strcmp(v, "fit");
    volume = pin_engine_setting_int("volume", 10);
    if (volume < 0) volume = 0;
    if (volume > 10) volume = 10;
    pin_log("fake-08: settings: scale %s, volume %d", fit_screen ? "fit" : "pixel", volume);
}

// audio: 22050 Hz mono S16 push stream; the kernel resamples to 48 kHz
enum { RATE = 22050, AUDIO_TARGET = 1500 };
static int audio_opened;
static int16_t audio_buf[4096];

static void audio_stop(void) {
    if (audio_opened) pin_abi()->audio_close();
    audio_opened = 0;
}
static void audio_start(void) {
    audio_stop();
    struct pin_audio_config cfg = {RATE, 1, PIN_AUDIO_S16, 4096};
    if (PIN_ABI_HAS(pin_abi(), audio_open) && PIN_ABI_HAS(pin_abi(), audio_write) && PIN_ABI_HAS(pin_abi(), audio_queued) &&
        pin_abi()->audio_open(&cfg) == 0) {
        if (cfg.channels == 1 && cfg.format == PIN_AUDIO_S16 && cfg.rate == RATE) audio_opened = 1;
        else pin_abi()->audio_close();
    }
    pin_log("fake-08: audio %s", audio_opened ? "on (22050 Hz mono)" : "off");
}
static void audio_pump(void) {
    if (!audio_opened) return;
    int queued = pin_abi()->audio_queued();
    if (queued < 0) { audio_stop(); return; }
    int want = AUDIO_TARGET - queued;
    while (want > 0) {
        int n = want > 4096 ? 4096 : want;
        audio->FillMonoAudioBuffer(audio_buf, 0, (size_t)n);
        if (volume < 10) for (int i = 0; i < n; i++) audio_buf[i] = (int16_t)(audio_buf[i] * volume / 10);
        int k = pin_abi()->audio_write(audio_buf, (uint32_t)n);
        if (k <= 0) break;
        want -= k;
    }
}

static int clock_reset = 1;
static void lifecycle(const struct pin_event *ev) {
    if (ev->type == PIN_EV_PAUSED || ev->type == PIN_EV_SUSPENDING) { audio_stop(); clock_reset = 1; }
    if (ev->type == PIN_EV_RESUMED) { audio_start(); clock_reset = 1; }
}

static void read_input(void) {
    uint8_t held = 0;
    int l = 0, r = 0, u = 0, d = 0, o = 0, x = 0, p = 0;
    for (int s = 0; s < 4; s++) {
        l |= pin_pad_down(s, PIN_PAD_LEFT); r |= pin_pad_down(s, PIN_PAD_RIGHT);
        u |= pin_pad_down(s, PIN_PAD_UP); d |= pin_pad_down(s, PIN_PAD_DOWN);
        o |= pin_pad_down(s, PIN_PAD_A) | pin_pad_down(s, PIN_PAD_Y);
        x |= pin_pad_down(s, PIN_PAD_B) | pin_pad_down(s, PIN_PAD_X);
        p |= pin_pad_down(s, PIN_PAD_START);
        int ax = pin_pad_axis(s, PIN_PAD_AXIS_LX), ay = pin_pad_axis(s, PIN_PAD_AXIS_LY);
        l |= ax < -12000; r |= ax > 12000; u |= ay < -12000; d |= ay > 12000;
    }
    l |= pin_key_down(PIN_KEY_LEFT); r |= pin_key_down(PIN_KEY_RIGHT);
    u |= pin_key_down(PIN_KEY_UP); d |= pin_key_down(PIN_KEY_DOWN);
    o |= pin_key_down(PIN_KEY_Z) | pin_key_down(PIN_KEY_C) | pin_key_down(PIN_KEY_N);
    x |= pin_key_down(PIN_KEY_X) | pin_key_down(PIN_KEY_V) | pin_key_down(PIN_KEY_M);
    p |= pin_key_down(PIN_KEY_ENTER) | pin_key_down(PIN_KEY_P);
    if (l) held |= P8_KEY_LEFT;
    if (r) held |= P8_KEY_RIGHT;
    if (u) held |= P8_KEY_UP;
    if (d) held |= P8_KEY_DOWN;
    if (o) held |= P8_KEY_O;
    if (x) held |= P8_KEY_X;
    if (p) held |= P8_KEY_PAUSE;
    in_down = held & ~in_held;
    in_held = held;
}

// Map a screen pixel to the PICO-8 framebuffer for the cart's screen mode (poke(0x5f2c, n)).
static inline void map_mode(int mode, int x, int y, int &sx, int &sy) {
    sx = x; sy = y;
    switch (mode) {
    case 1: sx = x / 2; break;
    case 2: sy = y / 2; break;
    case 3: sx = x / 2; sy = y / 2; break;
    case 5: if (x >= 64) sx = 127 - x; break;
    case 6: if (y >= 64) sy = 127 - y; break;
    case 7: if (x >= 64) sx = 127 - x; if (y >= 64) sy = 127 - y; break;
    case 129: sx = 127 - x; break;
    case 130: sy = 127 - y; break;
    case 131: sx = 127 - x; sy = 127 - y; break;
    case 133: sx = y; sy = 127 - x; break;
    case 134: sx = 127 - x; sy = 127 - y; break;
    case 135: sx = 127 - y; sy = x; break;
    default: break;
    }
}

static void render(void) {
    uint8_t *pfb = vm->GetPicoInteralFb();
    uint8_t *pal = vm->GetScreenPaletteMap();
    int mode = memory->drawState.drawMode;
    for (int y = 0; y < 128; y++) {
        uint32_t *row = fb.pixels + y * fb.pitch;
        for (int x = 0; x < 128; x++) {
            int sx, sy;
            map_mode(mode, x, y, sx, sy);
            row[x] = palette[pal[getPixelNibble(sx, sy, pfb)] & 0x8f];
        }
    }
}

static void present(void) {
    struct pin_bo *b = &fb.bo[fb.cur];
    if (b->flags & PIN_BO_CACHED) pin_cache_clean(b->map, (size_t)b->size);
    int side = screen_w < screen_h ? screen_w : screen_h;
    int scale = side / 128;
    if (scale < 1) scale = 1;
    int sz = fit_screen ? side : 128 * scale;
    struct pin_plane pl = {};
    pl.bo_handle = b->handle; pl.format = PIN_FMT_XRGB8888;
    pl.pitch = fb.pitch * 4; pl.src_w = 128; pl.src_h = 128;
    pl.dst_x = (screen_w - sz) / 2; pl.dst_y = (screen_h - sz) / 2; pl.dst_w = sz; pl.dst_h = sz;
    pl.alpha = 255; pl.filter = PIN_FILTER_NEAREST;
    pin_abi()->display_commit(&pl, 1, PIN_COMMIT_WAIT);
    fb.cur ^= 1; fb.pixels = (uint32_t *)fb.bo[fb.cur].map;
}

static void notice(const char *text) {
    struct pin_fb ui;
    if (pin_fb_init(&ui, 640, 360) < 0) return;
    while (!pin_quit_requested()) {
        pin_input_update();
        if (pin_key_pressed(PIN_KEY_ESCAPE) || pin_pad_pressed(0, PIN_PAD_B)) break;
        pin_fb_clear(&ui, PIN_RGB(29, 43, 83));
        pin_fb_text(&ui, 32, 40, 3, PIN_RGB(255, 241, 232), "fake-08");
        pin_fb_text(&ui, 32, 80, 1, PIN_RGB(194, 195, 199), "Runs PICO-8 carts (.p8, .p8.png). Not affiliated with Lexaloffle.");
        pin_fb_text(&ui, 32, 130, 1, PIN_RGB(255, 236, 39), text);
        pin_fb_text(&ui, 32, 300, 1, PIN_RGB(194, 195, 199), "B / Escape: close");
        pin_fb_present(&ui);
    }
    pin_fb_free(&ui);
}

enum { IT_RESET = 1, IT_KEYS, IT_PADS, IT_ABOUT };
static struct pin_overlay_item menu[] = {
    {.id = IT_RESET, .kind = PIN_OVI_BUTTON, .flags = PIN_OVF_RESUMES | PIN_OVF_CONFIRM, .label = "Reset cart"},
    {.id = IT_KEYS, .kind = PIN_OVI_INFO, .label = "Keyboard", .text = "Arrows, Z/C/N = O, X/V/M = X, Enter/P = pause"},
    {.id = IT_PADS, .kind = PIN_OVI_INFO, .label = "Controller", .text = "D-pad/stick, A/Y = O, B/X = X, Start = pause"},
    {.id = IT_ABOUT, .kind = PIN_OVI_INFO, .label = "Engine", .text = "fake-08 by jtothebell (MIT). Not official PICO-8."},
};

static int app_main(void) {
    pin_log("fake-08: start");
    const struct pin_engine_launch *l = pin_engine_launch();
    if (!l || !pin_engine_content(0)) { notice("Start a PICO-8 cart from the dashboard."); return 0; }
    std::string path = pin_engine_content(0);
    size_t probe_len = 0;
    void *probe = pin_game_load(path.c_str(), &probe_len);
    if (!probe) { notice("The cart file is missing."); return 1; }
    free(probe);
    g_cart_dir = getDirectory(path);

    if (pin_fb_init(&fb, 128, 128) < 0) return 1;
    pin_screen_size(&screen_w, &screen_h);

    host = new Host();
    memory = new PicoRam();
    audio = new Audio(memory);
    vm = new Vm(host, memory, nullptr, nullptr, audio);
    host->setUpPaletteColors();
    Color *pc = host->GetPaletteColors();
    for (int i = 0; i < 144; i++) palette[i] = PIN_RGB(pc[i].Red, pc[i].Green, pc[i].Blue);

    std::string file = path.substr(g_cart_dir.size() ? g_cart_dir.size() + 1 : 0);
    pin_log("fake-08: cart %s (dir '%s')", file.c_str(), g_cart_dir.c_str());
    vm->QueueCartChange(file);

    pin_input_event_hook = lifecycle;
    audio_start();
    pin_overlay_set("fake-08", menu, sizeof menu / sizeof menu[0]);

    uint64_t last = pin_time_us(), acc = 0;
    const uint64_t frame_us = 1000000 / 60;
    uint64_t frames = 0, flushed_at = last;
    while (!pin_quit_requested()) {
        pin_input_update();
        if (pin_engine_settings_changed()) read_settings();   // also while paused: the change shows behind the mini-dash
        if (pin_save_requested()) vm->flushCartData();
        if (pin_quit_requested()) break;
        if (pin_key_pressed(PIN_KEY_ESCAPE)) { pin_request_quit(); continue; }
        struct pin_event ev;
        while (pin_overlay_next(&ev)) {
            if (ev.code == IT_RESET) vm->QueueCartChange(file);
        }
        uint64_t now = pin_time_us();
        if (pin_paused()) { clock_reset = 1; present(); continue; }
        if (clock_reset) { last = now; acc = frame_us; clock_reset = 0; }
        acc += now - last; last = now;
        if (acc > frame_us * 3) acc = frame_us;
        read_input();
        int steps = 0;
        while (acc >= frame_us && steps < 2) {
            vm->Step();
            acc -= frame_us; steps++; frames++;
            in_down = 0;
        }
        if (now - flushed_at > 2000000) { vm->flushCartData(); flushed_at = now; }
        audio_pump();
        render();
        present();
    }
    pin_log("fake-08: quit after %llu frames", (unsigned long long)frames);
    vm->CloseCart();   // flushes cart data through Host::saveCartData
    audio_stop();
    pin_overlay_clear();
    pin_input_event_hook = NULL;
    pin_fb_free(&fb);
    return 0;
}

int pin_main(int argc, char **argv) {
    (void)argc; (void)argv;
    return app_main();
}
