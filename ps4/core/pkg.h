#pragma once
// Чтение заголовка PS4 PKG (без расшифровки): Content ID, CUSA, тип содержимого, размер.
#include <cstdint>
#include <string>

namespace nexus {

enum class PkgKind { Unknown, Game, Patch, AddonContent, AddonNoContent, Theme };

struct PkgInfo {
    bool valid = false;
    std::string error;
    std::string contentId;  // IV0000-NXPS00001_00-...
    std::string titleId;    // CUSA00000 (или иной ID для homebrew)
    uint32_t contentType = 0;
    PkgKind kind = PkgKind::Unknown;
    uint64_t declaredSize = 0;  // pkg_size из заголовка
};

// Разбор первых байтов файла (нужно не меньше 0x440).
PkgInfo ParsePkgHeader(const uint8_t* data, size_t len);
PkgInfo ReadPkgInfo(const std::string& path);

const char* RuLabel(PkgKind k);
// Тип пакета для BGFT: "PS4GD", "PS4AC", "PS4AL", "PS4DP".
const char* BgftPackageType(PkgKind k);

}  // namespace nexus
