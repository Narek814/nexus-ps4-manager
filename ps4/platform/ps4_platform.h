#pragma once
#include "../ui/platform.h"

namespace nexus {

class Ps4Platform : public Platform {
public:
    Ps4Platform();
    ~Ps4Platform() override;
    std::string AppDir() override;
    std::string DataDir() override;
    std::vector<std::string> CatalogDirs() override;
    std::vector<LibraryDir> LibraryDirs() override;
    std::string ExportDir() override;
    HttpTransport* Http() override;
    void SetInsecureHttps(bool allow) override;
    InstallResult Install(const std::string& path, const PkgInfo& info, const std::string& title) override;
    std::string NowIso() override;
    std::string SystemInfo() override;

private:
    struct Impl;
    Impl* d_;
};

}  // namespace nexus
