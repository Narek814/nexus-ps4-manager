// Отладочная сборка интерфейса для Linux: прогон сценария нажатий и сохранение скриншотов в PNG.
// Использование: nexus-desktop <app_dir> <data_dir> <out_dir> "R1,DOWN,X,SHOT:catalog,..."
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "../ui/app.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb/stb_image_write.h"

using namespace nexus;

// HTTP-заглушка: http://local/<имя> → <data_dir>/www/<имя>, с поддержкой Range.
class LocalHttp : public HttpTransport {
public:
    explicit LocalHttp(std::string root) : root_(std::move(root)) {}
    std::string Get(const std::string& url, int64_t from, const std::function<bool(int, int64_t)>& onStart,
                    const std::function<bool(const uint8_t*, size_t)>& onData) override {
        const std::string prefix = "http://local/";
        if (url.compare(0, prefix.size(), prefix) != 0) return "Нет сети в отладочной сборке";
        FILE* f = fopen((root_ + "/" + url.substr(prefix.size())).c_str(), "rb");
        if (!f) { onStart(404, -1); return ""; }
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, from, SEEK_SET);
        if (!onStart(from > 0 ? 206 : 200, size - from)) { fclose(f); return ""; }
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
            usleep(2000);  // имитация скорости сети
            if (!onData((const uint8_t*)buf, n)) break;
        }
        fclose(f);
        return "";
    }

private:
    std::string root_;
};

class DesktopPlatform : public Platform {
public:
    DesktopPlatform(std::string app, std::string data) : app_(std::move(app)), data_(std::move(data)), http_(data_ + "/www") {
        mkdir(data_.c_str(), 0777);
        mkdir((data_ + "/downloads").c_str(), 0777);
    }
    std::string AppDir() override { return app_; }
    std::string DataDir() override { return data_; }
    std::vector<std::string> CatalogDirs() override { return {data_ + "/catalog", data_ + "/usb/nexus"}; }
    std::vector<LibraryDir> LibraryDirs() override {
        return {{data_ + "/downloads", "Загрузки Nexus", true}, {data_ + "/usb", "USB 1", false}};
    }
    std::string ExportDir() override { return data_ + "/usb/nexus"; }
    HttpTransport* Http() override { return &http_; }
    void SetInsecureHttps(bool) override {}
    InstallResult Install(const std::string& path, const PkgInfo& info, const std::string&) override {
        return {true, "Отладочная сборка: установка " + info.contentId + " не выполняется (" + path + ")"};
    }
    std::string NowIso() override {
        char buf[32];
        time_t t = time(nullptr);
        strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));
        return buf;
    }
    std::string SystemInfo() override { return "Linux (отладочная сборка)"; }

private:
    std::string app_, data_;
    LocalHttp http_;
};

static bool SavePng(SDL_Surface* s, const std::string& path) {
    std::vector<uint8_t> rgb((size_t)s->w * s->h * 3);
    for (int y = 0; y < s->h; y++) {
        const uint32_t* row = (const uint32_t*)((const uint8_t*)s->pixels + (size_t)y * s->pitch);
        for (int x = 0; x < s->w; x++) {
            uint32_t p = row[x];
            uint8_t* o = &rgb[((size_t)y * s->w + x) * 3];
            o[0] = (uint8_t)(p >> 16); o[1] = (uint8_t)(p >> 8); o[2] = (uint8_t)p;
        }
    }
    return stbi_write_png(path.c_str(), s->w, s->h, 3, rgb.data(), s->w * 3) != 0;
}

int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: %s app_dir data_dir out_dir script\n", argv[0]); return 2; }
    std::string appDir = argv[1], dataDir = argv[2], outDir = argv[3], script = argv[4];
    SDL_Surface* screen = SDL_CreateRGBSurfaceWithFormat(0, kScreenW, kScreenH, 32, SDL_PIXELFORMAT_ARGB8888);
    FT_Library ft;
    if (!screen || FT_Init_FreeType(&ft) != 0) { fprintf(stderr, "init failed\n"); return 1; }
    DesktopPlatform platform(appDir, dataDir);
    App app(&platform);
    std::string err;
    if (!app.Init(ft, appDir + "/assets/fonts", &err)) { fprintf(stderr, "%s\n", err.c_str()); return 1; }

    struct { const char* name; Btn b; } keys[] = {{"UP", Btn::Up}, {"DOWN", Btn::Down}, {"LEFT", Btn::Left}, {"RIGHT", Btn::Right},
        {"X", Btn::Cross}, {"O", Btn::Circle}, {"SQ", Btn::Square}, {"TRI", Btn::Triangle}, {"L1", Btn::L1}, {"R1", Btn::R1},
        {"OPT", Btn::Options}};
    uint32_t now = 1000;
    size_t pos = 0;
    while (pos <= script.size()) {
        size_t comma = script.find(',', pos);
        std::string tok = script.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        pos = comma == std::string::npos ? script.size() + 1 : comma + 1;
        if (tok.empty()) continue;
        if (tok.compare(0, 5, "SHOT:") == 0) {
            app.Tick(now);
            app.Render(screen);
            std::string path = outDir + "/" + tok.substr(5) + ".png";
            printf("%s %s\n", SavePng(screen, path) ? "saved" : "FAILED", path.c_str());
        } else if (tok.compare(0, 5, "WAIT:") == 0) {
            int ms = atoi(tok.c_str() + 5);
            for (int t = 0; t < ms; t += 50) { usleep(50000); now += 50; app.Tick(now); }
        } else {
            bool found = false;
            for (auto& k : keys)
                if (tok == k.name) { app.Press(k.b); app.Release(k.b); found = true; }
            if (!found) { fprintf(stderr, "unknown token %s\n", tok.c_str()); return 2; }
            now += 120;
            app.Tick(now);
        }
    }
    SDL_FreeSurface(screen);
    return 0;
}
