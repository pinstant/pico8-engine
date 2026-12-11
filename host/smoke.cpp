// Host smoke test: runs a cart for N frames with the real fake-08 core and the
// Pinstant Host code, using stub pin_* calls. Prints a screen digest.
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <stdint.h>
#include "vm.h"
#include "PicoRam.h"
#include "Audio.h"
#include "host.h"
#include "hostVmShared.h"
#include "nibblehelpers.h"
#include "logger.h"
#include "filehelpers.h"
static uint64_t fake_us;
extern "C" uint64_t p8c_time_us(void) { return fake_us; }
extern "C" void p8c_log_text(const char *s) { printf("%s", s); }
static void pin_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
static int pin_quit_requested(void) { return 0; }
static std::string save_dir = "host/out/";
static void *pin_save_load(const char *n, size_t *len) {
    std::string s = get_file_contents(save_dir + n); if (s.empty()) return nullptr;
    void *p = malloc(s.size()); memcpy(p, s.data(), s.size()); *len = s.size(); return p; }
static int pin_save_write(const char *n, const void *d, size_t len) {
    FILE *f = fopen((save_dir + n).c_str(), "wb"); if (!f) return -1; fwrite(d, 1, len, f); fclose(f); return 0; }
// ---------------------------------------------------------------- logger (replaces logger.cpp)
static bool g_verbose = true;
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


int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: smoke <cart> <frames> [held-mask]\n"); return 2; }
    std::string path = argv[1];
    int frames = atoi(argv[2]);
    g_cart_dir = getDirectory(path);
    Host *host = new Host();
    PicoRam *memory = new PicoRam();
    Audio *audio = new Audio(memory);
    Vm *vm = new Vm(host, memory, nullptr, nullptr, audio);
    host->setUpPaletteColors();
    std::string file = path.substr(g_cart_dir.size() ? g_cart_dir.size() + 1 : 0);
    vm->QueueCartChange(file);
    int16_t abuf[368]; long long energy = 0;
    for (int f = 0; f < frames; f++) {
        in_held = (argc > 3 && f > frames / 2) ? (uint8_t)atoi(argv[3]) : 0;
        in_down = (f == frames / 2 + 1) ? in_held : 0;
        vm->Step(); fake_us += 16667;
        audio->FillMonoAudioBuffer(abuf, 0, 368);
        for (int i = 0; i < 368; i++) energy += abuf[i] < 0 ? -abuf[i] : abuf[i];
    }
    vm->flushCartData();
    uint8_t *fb = vm->GetPicoInteralFb(); uint8_t *pal = vm->GetScreenPaletteMap();
    static const char *glyph = ".0123456789abcdef";
    int counts[16] = {0};
    for (int y = 0; y < 128; y += 4) { for (int x = 0; x < 128; x += 2) { int c = pal[getPixelNibble(x, y, fb)] & 15; putchar(glyph[c + 1]); } putchar('\n'); }
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) counts[pal[getPixelNibble(x, y, fb)] & 15]++;
    printf("colours:"); for (int i = 0; i < 16; i++) printf(" %d", counts[i]); printf("\naudio energy: %lld\n", energy);
    return 0;
}
