// Платформенный слой PS4: пути, HTTP(S) через sceHttp, установка PKG через очередь загрузок системы (BGFT).
#include "ps4_platform.h"

#include <orbis/AppInstUtil.h>
#include <orbis/Bgft.h>
#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>
#include <sys/stat.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>

namespace nexus {

namespace {

std::string Hex(int32_t code) {
    char buf[16];
    snprintf(buf, sizeof buf, "0x%08X", (uint32_t)code);
    return buf;
}

bool IsDir(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

std::atomic<bool> g_insecure{false};

// Принимаем сертификат, не прошедший проверку, только если пользователь сам включил это в настройках.
int32_t SslCallback(int32_t, uint32_t verifyErr, void* const[], int32_t, void*) {
    return (verifyErr == 0 || g_insecure.load()) ? 0 : -1;
}

class Ps4Http : public HttpTransport {
public:
    bool Init(std::string& err) {
        int r;
        if ((r = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET)) < 0) { err = "модуль Net " + Hex(r); return false; }
        if ((r = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL)) < 0) { err = "модуль Ssl " + Hex(r); return false; }
        if ((r = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP)) < 0) { err = "модуль Http " + Hex(r); return false; }
        sceNetInit();
        int net = sceNetPoolCreate("nexus_net", 64 * 1024, 0);
        if (net < 0) { err = "sceNetPoolCreate " + Hex(net); return false; }
        int ssl = sceSslInit(256 * 1024);
        if (ssl < 0) { err = "sceSslInit " + Hex(ssl); return false; }
        http_ = sceHttpInit(net, ssl, 256 * 1024);
        if (http_ < 0) { err = "sceHttpInit " + Hex(http_); return false; }
        tmpl_ = sceHttpCreateTemplate(http_, "NexusPS4Manager/1.0", ORBIS_HTTP_VERSION_1_1, 1);
        if (tmpl_ < 0) { err = "sceHttpCreateTemplate " + Hex(tmpl_); return false; }
        sceHttpSetConnectTimeOut(tmpl_, 30 * 1000 * 1000);
        sceHttpSetResolveTimeOut(tmpl_, 30 * 1000 * 1000);
        sceHttpsSetSslCallback(tmpl_, SslCallback, nullptr);
        return true;
    }

    std::string Get(const std::string& url, int64_t from, const std::function<bool(int, int64_t)>& onStart,
                    const std::function<bool(const uint8_t*, size_t)>& onData) override {
        if (tmpl_ < 0) return "Сеть не инициализирована";
        int conn = sceHttpCreateConnectionWithURL(tmpl_, url.c_str(), true);
        if (conn < 0) return "Не удалось подключиться (" + Hex(conn) + ")";
        int req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url.c_str(), 0);
        if (req < 0) { sceHttpDeleteConnection(conn); return "Ошибка запроса (" + Hex(req) + ")"; }
        std::string result;
        if (from > 0) {
            std::string range = "bytes=" + std::to_string(from) + "-";
            sceHttpAddRequestHeader(req, "Range", range.c_str(), 0);
        }
        int r = sceHttpSendRequest(req, nullptr, 0);
        if (r < 0) {
            result = "Сервер недоступен (" + Hex(r) + ")";
        } else {
            int status = 0;
            sceHttpGetStatusCode(req, &status);
            int lenType = 0;
            size_t len = 0;
            int64_t length = -1;
            if (sceHttpGetResponseContentLength(req, &lenType, &len) >= 0 && lenType == ORBIS_HTTP_CONTENTLEN_EXIST) length = (int64_t)len;
            if (onStart(status, length)) {
                std::vector<uint8_t> buf(64 * 1024);
                for (;;) {
                    int n = sceHttpReadData(req, buf.data(), (uint32_t)buf.size());
                    if (n < 0) { result = "Обрыв соединения (" + Hex(n) + ")"; break; }
                    if (n == 0) break;
                    if (!onData(buf.data(), (size_t)n)) break;
                }
            }
        }
        sceHttpDeleteRequest(req);
        sceHttpDeleteConnection(conn);
        return result;
    }

private:
    int http_ = -1, tmpl_ = -1;
};

}  // namespace

struct Ps4Platform::Impl {
    Ps4Http http;
    std::string httpError;
    bool bgftReady = false, appInstReady = false;
    std::string bgftError;
    std::vector<uint8_t> bgftHeap;
};

Ps4Platform::Ps4Platform() : d_(new Impl) {
    mkdir("/data/nexus", 0777);
    mkdir("/data/nexus/catalog", 0777);
    mkdir("/data/nexus/downloads", 0777);
    if (!d_->http.Init(d_->httpError)) printf("[nexus] http init: %s\n", d_->httpError.c_str());
}

Ps4Platform::~Ps4Platform() { delete d_; }

std::string Ps4Platform::AppDir() { return "/app0"; }
std::string Ps4Platform::DataDir() { return "/data/nexus"; }

std::vector<std::string> Ps4Platform::CatalogDirs() {
    return {"/data/nexus/catalog", "/mnt/usb0/nexus", "/mnt/usb1/nexus"};
}

std::vector<LibraryDir> Ps4Platform::LibraryDirs() {
    std::vector<LibraryDir> v{{"/data/nexus/downloads", "Загрузки Nexus", true}};
    if (IsDir("/data/pkg")) v.push_back({"/data/pkg", "/data/pkg", false});
    if (IsDir("/mnt/usb0")) v.push_back({"/mnt/usb0", "USB 1", false});
    if (IsDir("/mnt/usb1")) v.push_back({"/mnt/usb1", "USB 2", false});
    return v;
}

std::string Ps4Platform::ExportDir() {
    for (const char* usb : {"/mnt/usb0", "/mnt/usb1"})
        if (IsDir(usb)) {
            std::string dir = std::string(usb) + "/nexus";
            mkdir(dir.c_str(), 0777);
            return dir;
        }
    return "";
}

HttpTransport* Ps4Platform::Http() { return &d_->http; }
void Ps4Platform::SetInsecureHttps(bool allow) { g_insecure = allow; }

InstallResult Ps4Platform::Install(const std::string& path, const PkgInfo& info, const std::string& title) {
    // Ленивая инициализация системных служб установки.
    if (!d_->bgftReady && d_->bgftError.empty()) {
        int r = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_BGFT);
        if (r < 0) d_->bgftError = "модуль BGFT " + Hex(r);
        else {
            d_->bgftHeap.resize(0x100000);
            OrbisBgftInitParams p{};
            p.heap = d_->bgftHeap.data();
            p.heapSize = d_->bgftHeap.size();
            r = sceBgftServiceIntInit(&p);
            if (r < 0) d_->bgftError = "sceBgftServiceIntInit " + Hex(r);
            else d_->bgftReady = true;
        }
    }
    if (!d_->appInstReady && sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_APP_INST_UTIL) >= 0 &&
        sceAppInstUtilInitialize() >= 0)
        d_->appInstReady = true;

    if (d_->bgftReady) {
        int32_t user = -1;
        sceUserServiceInitialize(nullptr);
        sceUserServiceGetInitialUser(&user);
        std::string name = title.empty() ? info.contentId : title;
        OrbisBgftDownloadParamEx p{};
        p.params.userId = user;
        p.params.entitlementType = 5;
        p.params.id = info.contentId.c_str();
        p.params.contentUrl = path.c_str();
        p.params.contentName = name.c_str();
        p.params.iconPath = "";
        p.params.playgoScenarioId = "0";
        p.params.option = ORBIS_BGFT_TASK_OPT_DISABLE_CDN_QUERY_PARAM;
        p.params.packageType = BgftPackageType(info.kind);
        p.params.packageSubType = "";
        p.params.packageSize = (uint32_t)info.declaredSize;
        p.slot = 0;
        OrbisBgftTaskId task = -1;
        int r = sceBgftServiceIntDownloadRegisterTaskByStorageEx(&p, &task);
        if (r == (int)0x80990088) return {false, "Этот PKG уже установлен или уже стоит в очереди установки (" + Hex(r) + ")"};
        if (r >= 0) {
            r = sceBgftServiceDownloadStartTask(task);
            if (r >= 0) return {true, "Установка добавлена в очередь загрузок PS4. Ход установки — в «Уведомления» → «Загрузки»."};
            return {false, "Система не запустила установку: sceBgftServiceDownloadStartTask " + Hex(r)};
        }
        d_->bgftError = "sceBgftServiceIntDownloadRegisterTaskByStorageEx " + Hex(r);
    }
    if (d_->appInstReady) {
        int r = sceAppInstUtilAppInstallPkg(path.c_str(), nullptr);
        if (r >= 0) return {true, "Установка запущена системой. Ход установки — в «Уведомления» → «Загрузки»."};
        return {false, "Установка не запущена: " + d_->bgftError + "; sceAppInstUtilAppInstallPkg " + Hex(r)};
    }
    return {false, "Службы установки PS4 недоступны: " + d_->bgftError};
}

std::string Ps4Platform::NowIso() {
    char buf[32];
    time_t t = time(nullptr);
    strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));
    return buf;
}

std::string Ps4Platform::SystemInfo() {
    OrbisKernelSwVersion v{};
    v.Size = sizeof v;
    std::string fw = sceKernelGetSystemSwVersion(&v) >= 0 ? std::string(v.VersionString) : "неизвестна";
    std::string s = "Прошивка:" + fw;
    if (!d_->httpError.empty()) s += " · сеть: ошибка " + d_->httpError;
    return s;
}

}  // namespace nexus
