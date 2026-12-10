#include "covers.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../core/sha256.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../third_party/stb/stb_image.h"

namespace nexus {

static const size_t kMaxCoverBytes = 8 * 1024 * 1024;

// Масштабирование с обрезкой по центру (cover-fit), билинейно.
static std::vector<uint32_t> Fit(const uint8_t* rgba, int sw, int sh, int dw, int dh) {
    std::vector<uint32_t> out((size_t)dw * dh);
    double scale = std::max((double)dw / sw, (double)dh / sh);
    double ox = (sw * scale - dw) / 2, oy = (sh * scale - dh) / 2;
    for (int y = 0; y < dh; y++) {
        double fy = (y + oy) / scale - 0.5;
        int y0 = std::max(0, std::min(sh - 1, (int)fy)), y1 = std::min(sh - 1, y0 + 1);
        double ty = std::max(0.0, std::min(1.0, fy - y0));
        for (int x = 0; x < dw; x++) {
            double fx = (x + ox) / scale - 0.5;
            int x0 = std::max(0, std::min(sw - 1, (int)fx)), x1 = std::min(sw - 1, x0 + 1);
            double tx = std::max(0.0, std::min(1.0, fx - x0));
            uint32_t px = 0xFF000000u;
            for (int ch = 0; ch < 3; ch++) {
                double a = rgba[((size_t)y0 * sw + x0) * 4 + ch], b = rgba[((size_t)y0 * sw + x1) * 4 + ch];
                double c = rgba[((size_t)y1 * sw + x0) * 4 + ch], d = rgba[((size_t)y1 * sw + x1) * 4 + ch];
                double v = (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty;
                px |= (uint32_t)(v + 0.5) << (16 - 8 * ch);
            }
            out[(size_t)y * dw + x] = px;
        }
    }
    return out;
}

CoverCache::CoverCache(HttpTransport* http, std::string cacheDir, int cardW, int cardH, int bigW, int bigH)
    : http_(http), dir_(std::move(cacheDir)), cw_(cardW), ch_(cardH), bw_(bigW), bh_(bigH) {
    mkdir(dir_.c_str(), 0777);
    thread_ = std::thread([this] { Worker(); });
}

CoverCache::~CoverCache() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    for (auto& kv : cards_) SDL_FreeSurface(kv.second);
    for (auto& kv : bigs_) SDL_FreeSurface(kv.second);
}

SDL_Surface* CoverCache::Card(const std::string& url) { return Get(url, false); }
SDL_Surface* CoverCache::Big(const std::string& url) { return Get(url, true); }

SDL_Surface* CoverCache::Get(const std::string& url, bool big) {
    if (url.empty()) return nullptr;
    auto& map = big ? bigs_ : cards_;
    auto it = map.find(url);
    if (it != map.end()) return it->second;
    std::lock_guard<std::mutex> lk(mu_);
    auto r = ready_.find(url);
    if (r == ready_.end()) {
        if (!requested_[url]) {
            requested_[url] = true;
            queue_.push_back(url);
            cv_.notify_all();
        }
        return nullptr;
    }
    if (r->second.failed) { map[url] = nullptr; return nullptr; }
    int w = big ? bw_ : cw_, h = big ? bh_ : ch_;
    auto& px = big ? r->second.big : r->second.card;
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s) {
        for (int y = 0; y < h; y++) memcpy((uint8_t*)s->pixels + (size_t)y * s->pitch, &px[(size_t)y * w], (size_t)w * 4);
    }
    map[url] = s;
    return s;
}

bool CoverCache::Fetch(const std::string& url, std::string& bytes) {
    auto readFile = [&](const std::string& p) {
        FILE* f = fopen(p.c_str(), "rb");
        if (!f) return false;
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0 && bytes.size() <= kMaxCoverBytes) bytes.append(buf, n);
        fclose(f);
        return bytes.size() <= kMaxCoverBytes;
    };
    if (!url.empty() && url[0] == '/') return readFile(url);
    if (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0) return false;
    const std::string cached = dir_ + "/" + Sha256Hex(url).substr(0, 32) + ".img";
    if (readFile(cached)) return true;
    bytes.clear();
    if (!http_) return false;
    bool ok = true;
    std::string err = http_->Get(url, 0,
        [&](int status, int64_t len) { ok = status == 200 && (len < 0 || len <= (int64_t)kMaxCoverBytes); return ok; },
        [&](const uint8_t* d, size_t n) {
            bytes.append((const char*)d, n);
            if (bytes.size() > kMaxCoverBytes) { ok = false; return false; }
            return true;
        });
    if (!ok || !err.empty() || bytes.empty()) return false;
    std::string tmp = cached + ".tmp";
    if (FILE* f = fopen(tmp.c_str(), "wb")) {
        fwrite(bytes.data(), 1, bytes.size(), f);
        fclose(f);
        rename(tmp.c_str(), cached.c_str());
    }
    return true;
}

void CoverCache::Worker() {
    while (true) {
        std::string url;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [this] { return stop_ || !queue_.empty(); });
            if (stop_) return;
            url = queue_.front();
            queue_.pop_front();
        }
        Decoded d;
        std::string bytes;
        int w = 0, h = 0, n = 0;
        uint8_t* rgba = nullptr;
        if (Fetch(url, bytes))
            rgba = stbi_load_from_memory((const stbi_uc*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
        if (!rgba || w <= 0 || h <= 0 || (int64_t)w * h > 16000000) d.failed = true;
        else {
            d.card = Fit(rgba, w, h, cw_, ch_);
            d.big = Fit(rgba, w, h, bw_, bh_);
        }
        if (rgba) stbi_image_free(rgba);
        std::lock_guard<std::mutex> lk(mu_);
        ready_[url] = std::move(d);
    }
}

}  // namespace nexus
