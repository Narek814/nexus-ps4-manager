#include "pkg.h"

#include <cstdio>

namespace nexus {

static uint32_t Be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t Be64(const uint8_t* p) { return (uint64_t)Be32(p) << 32 | Be32(p + 4); }

PkgInfo ParsePkgHeader(const uint8_t* d, size_t len) {
    PkgInfo info;
    if (len < 0x440) { info.error = "Файл слишком мал для PKG"; return info; }
    if (Be32(d) != 0x7F434E54) { info.error = "Не PS4 PKG (нет сигнатуры CNT)"; return info; }
    // content_id: 0x40, 0x24 байта, ASCII
    std::string cid;
    for (size_t i = 0; i < 0x24; i++) {
        char c = (char)d[0x40 + i];
        if (c == 0) break;
        if (c < 0x20 || c > 0x7E) { info.error = "Некорректный Content ID"; return info; }
        cid += c;
    }
    if (cid.size() < 16 || cid[6] != '-') { info.error = "Некорректный Content ID"; return info; }
    info.contentId = cid;
    info.titleId = cid.substr(7, 9);
    info.contentType = Be32(d + 0x74);
    switch (info.contentType) {
        case 0x1A: info.kind = PkgKind::Game; break;
        case 0x1B: info.kind = PkgKind::AddonContent; break;
        case 0x1C: info.kind = PkgKind::AddonNoContent; break;
        case 0x1E: info.kind = PkgKind::Patch; break;
        case 0x1F: info.kind = PkgKind::Theme; break;
        default: info.kind = PkgKind::Unknown; break;
    }
    info.declaredSize = Be64(d + 0x430);
    info.valid = true;
    return info;
}

PkgInfo ReadPkgInfo(const std::string& path) {
    uint8_t buf[0x440];
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { PkgInfo i; i.error = "Не удалось открыть файл"; return i; }
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    return ParsePkgHeader(buf, n);
}

const char* RuLabel(PkgKind k) {
    switch (k) {
        case PkgKind::Game: return "Игра";
        case PkgKind::Patch: return "Обновление";
        case PkgKind::AddonContent: return "Дополнение";
        case PkgKind::AddonNoContent: return "Дополнение (лицензия)";
        case PkgKind::Theme: return "Тема";
        default: return "Неизвестно";
    }
}

const char* BgftPackageType(PkgKind k) {
    switch (k) {
        case PkgKind::Patch: return "PS4DP";
        case PkgKind::AddonContent: return "PS4AC";
        case PkgKind::AddonNoContent: return "PS4AL";
        default: return "PS4GD";
    }
}

}  // namespace nexus
