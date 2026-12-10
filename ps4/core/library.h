#pragma once
// Локальная библиотека: поиск PKG-файлов в папках консоли и на USB.
#include <cstdint>
#include <string>
#include <vector>

#include "pkg.h"

namespace nexus {

struct LibraryDir {
    std::string path;
    std::string label;      // «Внутренняя память», «USB 1»...
    bool deletable = false; // удалять файлы разрешено только в папке загрузок приложения
};

struct LocalPkg {
    std::string path;
    std::string fileName;
    std::string location;
    bool deletable = false;
    int64_t size = 0;
    PkgInfo info;
};

// Ищет *.pkg (без учёта регистра) в каждой папке и в её подпапках на глубину maxDepth.
std::vector<LocalPkg> ScanLibrary(const std::vector<LibraryDir>& dirs, int maxDepth = 1);

// Удаляет файл, только если он лежит непосредственно в одной из deletable-папок. Возвращает текст ошибки.
std::string DeleteLocalPkg(const std::vector<LibraryDir>& dirs, const std::string& path);

}  // namespace nexus
