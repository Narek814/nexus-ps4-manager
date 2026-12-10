#pragma once
// Платформенный слой: то, что различается на PS4 и на Linux (для отладки интерфейса).
#include <string>
#include <vector>

#include "../core/downloads.h"
#include "../core/library.h"
#include "../core/pkg.h"

namespace nexus {

struct InstallResult {
    bool ok = false;
    std::string message;
};

class Platform {
public:
    virtual ~Platform() = default;
    virtual std::string AppDir() = 0;                       // ресурсы приложения (/app0)
    virtual std::string DataDir() = 0;                      // данные пользователя (/data/nexus)
    virtual std::vector<std::string> CatalogDirs() = 0;     // где искать *.json каталогов
    virtual std::vector<LibraryDir> LibraryDirs() = 0;      // где искать PKG (первая — папка загрузок)
    virtual std::string ExportDir() = 0;                    // куда сохранять отметки (USB), пусто — нет
    virtual HttpTransport* Http() = 0;
    virtual void SetInsecureHttps(bool allow) = 0;
    // Установка PKG документированным механизмом системы (очередь загрузок/установки PS4).
    virtual InstallResult Install(const std::string& path, const PkgInfo& info, const std::string& title) = 0;
    virtual std::string NowIso() = 0;
    virtual std::string SystemInfo() = 0;                   // версия прошивки и т. п.
};

}  // namespace nexus
