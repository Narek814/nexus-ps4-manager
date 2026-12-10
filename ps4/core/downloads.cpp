#include "downloads.h"

#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>

#include "json.h"
#include "pkg.h"
#include "sha256.h"

namespace nexus {

const char* RuLabel(DlState s) {
    switch (s) {
        case DlState::Queued: return "В очереди";
        case DlState::Running: return "Загрузка";
        case DlState::Paused: return "Пауза";
        case DlState::Verifying: return "Проверка";
        case DlState::Done: return "Готово";
        case DlState::Failed: return "Ошибка";
        default: return "Отменено";
    }
}

static const char* StateKey(DlState s) {
    switch (s) {
        case DlState::Queued: return "queued";
        case DlState::Running: return "running";
        case DlState::Paused: return "paused";
        case DlState::Verifying: return "verifying";
        case DlState::Done: return "done";
        case DlState::Failed: return "failed";
        default: return "canceled";
    }
}

static DlState StateFromKey(const std::string& k) {
    if (k == "queued") return DlState::Queued;
    if (k == "done") return DlState::Done;
    if (k == "failed") return DlState::Failed;
    if (k == "canceled") return DlState::Canceled;
    return DlState::Paused;  // running/verifying/paused после перезапуска — пауза
}

static int64_t FileSize(const std::string& p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 ? (int64_t)st.st_size : -1;
}

static bool ReadAll(const std::string& path, std::string& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

static bool WriteAtomic(const std::string& path, const std::string& data) {
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fclose(f) == 0 && ok;
    return ok && rename(tmp.c_str(), path.c_str()) == 0;
}

DownloadManager::DownloadManager(HttpTransport* http, std::string dir, std::string stateFile)
    : http_(http), dir_(std::move(dir)), stateFile_(std::move(stateFile)) {
    freeSpace = [](const std::string& d) -> int64_t {
        struct statvfs s;
        if (statvfs(d.c_str(), &s) != 0) return -1;
        return (int64_t)s.f_bavail * (int64_t)s.f_frsize;
    };
    mkdir(dir_.c_str(), 0777);
    Load();
}

DownloadManager::~DownloadManager() { StopWorker(); }

DownloadTask* DownloadManager::Find(int id) {
    for (auto& t : tasks_)
        if (t.id == id) return &t;
    return nullptr;
}

std::string DownloadManager::MakeDest(const std::string& url, const std::string& cusa) {
    // Имя файла — из URL (без query), только безопасные символы.
    std::string path = url.substr(0, url.find_first_of("?#"));
    std::string name = path.substr(path.find_last_of('/') + 1);
    std::string safe;
    for (char c : name)
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') safe += c;
    while (!safe.empty() && safe[0] == '.') safe.erase(0, 1);
    if (safe.empty()) safe = cusa.empty() ? "download" : cusa;
    if (safe.size() < 4 || safe.compare(safe.size() - 4, 4, ".pkg") != 0) safe += ".pkg";
    // Не перезаписываем чужие файлы: добавляем суффикс.
    std::string base = safe.substr(0, safe.size() - 4), dest = dir_ + "/" + safe;
    for (int i = 2;; i++) {
        bool used = FileSize(dest) >= 0 || FileSize(dest + ".part") >= 0;
        for (auto& t : tasks_) used |= t.dest == dest && t.state != DlState::Canceled;
        if (!used) return dest;
        dest = dir_ + "/" + base + "_" + std::to_string(i) + ".pkg";
    }
}

int DownloadManager::Add(const std::string& url, const std::string& title, const std::string& cusa, const std::string& sha256) {
    std::lock_guard<std::mutex> lk(mu_);
    DownloadTask t;
    t.id = nextId_++;
    t.url = url;
    t.title = title;
    t.cusa = cusa;
    t.sha256 = sha256;
    t.dest = MakeDest(url, cusa);
    tasks_.push_back(t);
    Save();
    cv_.notify_all();
    return t.id;
}

void DownloadManager::Pause(int id) {
    std::lock_guard<std::mutex> lk(mu_);
    auto* t = Find(id);
    if (!t) return;
    if (t->state == DlState::Queued) { t->state = DlState::Paused; Save(); }
    else if (t->state == DlState::Running) pauseReq_ = id;
}

void DownloadManager::Resume(int id) {
    std::lock_guard<std::mutex> lk(mu_);
    auto* t = Find(id);
    if (!t || (t->state != DlState::Paused && t->state != DlState::Failed)) return;
    t->state = DlState::Queued;
    t->error.clear();
    Save();
    cv_.notify_all();
}

void DownloadManager::Cancel(int id) {
    std::lock_guard<std::mutex> lk(mu_);
    auto* t = Find(id);
    if (!t) return;
    if (t->state == DlState::Running || t->state == DlState::Verifying) { cancelReq_ = id; return; }
    if (t->state == DlState::Done || t->state == DlState::Canceled) return;
    unlink((t->dest + ".part").c_str());
    t->state = DlState::Canceled;
    t->done = 0;
    Save();
}

void DownloadManager::Remove(int id) {
    std::lock_guard<std::mutex> lk(mu_);
    for (size_t i = 0; i < tasks_.size(); i++) {
        auto s = tasks_[i].state;
        if (tasks_[i].id == id && (s == DlState::Done || s == DlState::Canceled || s == DlState::Failed)) {
            if (s == DlState::Failed) unlink((tasks_[i].dest + ".part").c_str());
            tasks_.erase(tasks_.begin() + (long)i);
            Save();
            return;
        }
    }
}

std::vector<DownloadTask> DownloadManager::Snapshot() const {
    std::lock_guard<std::mutex> lk(mu_);
    return tasks_;
}

void DownloadManager::StartWorker() {
    if (worker_.joinable()) return;
    stop_ = false;
    worker_ = std::thread([this] {
        while (true) {
            {
                std::unique_lock<std::mutex> lk(mu_);
                cv_.wait(lk, [this] {
                    if (stop_) return true;
                    for (auto& t : tasks_) if (t.state == DlState::Queued) return true;
                    return false;
                });
                if (stop_) return;
            }
            RunOnce();
        }
    });
}

void DownloadManager::StopWorker() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
        if (activeId_) pauseReq_ = activeId_;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

bool DownloadManager::RunOnce() {
    int id = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (auto& t : tasks_)
            if (t.state == DlState::Queued) { id = t.id; break; }
        if (!id) return false;
    }
    Process(id);
    return true;
}

void DownloadManager::Process(int id) {
    DownloadTask t;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto* p = Find(id);
        if (!p) return;
        p->state = DlState::Running;
        p->speed = 0;
        activeId_ = id;
        pauseReq_ = 0;
        cancelReq_ = 0;
        t = *p;
        Save();
    }
    const std::string part = t.dest + ".part";
    if (t.restartFromZero) unlink(part.c_str());
    int64_t have = FileSize(part);
    if (have < 0) have = 0;

    FILE* f = fopen(part.c_str(), have > 0 ? "ab" : "wb");
    std::string err, cbErr;
    int64_t total = -1, done = have;
    bool stoppedByUser = false;
    using Clock = std::chrono::steady_clock;
    auto windowStart = Clock::now();
    int64_t windowBytes = 0;

    auto update = [&](bool force) {
        auto now = Clock::now();
        double sec = std::chrono::duration<double>(now - windowStart).count();
        if (!force && sec < 0.5) return;
        std::lock_guard<std::mutex> lk(mu_);
        auto* p = Find(id);
        if (!p) return;
        p->done = done;
        p->total = total;
        if (sec > 0) p->speed = p->speed == 0 ? windowBytes / sec : p->speed * 0.6 + (windowBytes / sec) * 0.4;
        windowStart = now;
        windowBytes = 0;
    };

    if (!f) err = "Не удалось создать файл в " + dir_;
    else {
        err = http_->Get(t.url, have,
            [&](int status, int64_t len) {
                if (status == 206) total = len >= 0 ? have + len : -1;
                else if (status == 200) {
                    if (have > 0) {  // сервер не поддерживает Range — начинаем заново
                        fclose(f);
                        f = fopen(part.c_str(), "wb");
                        if (!f) { cbErr = "Не удалось перезаписать файл"; return false; }
                        done = have = 0;
                    }
                    total = len;
                } else {
                    cbErr = "Сервер ответил HTTP " + std::to_string(status);
                    return false;
                }
                if (total > 0 && freeSpace) {
                    int64_t space = freeSpace(dir_);
                    if (space >= 0 && space < total - done) {
                        cbErr = "Недостаточно места: нужно " + FormatBytes(total - done) + ", свободно " + FormatBytes(space);
                        return false;
                    }
                }
                update(true);
                return true;
            },
            [&](const uint8_t* data, size_t len) {
                if (pauseReq_ == id || cancelReq_ == id) { stoppedByUser = true; return false; }
                if (fwrite(data, 1, len, f) != len) { cbErr = "Ошибка записи (диск заполнен?)"; return false; }
                done += (int64_t)len;
                windowBytes += (int64_t)len;
                if (total >= 0 && done > total) { cbErr = "Сервер прислал больше данных, чем заявил"; return false; }
                update(false);
                return true;
            });
        if (f) fclose(f);
        if (!cbErr.empty()) err = cbErr;
        if (stoppedByUser) err.clear();
    }

    update(true);
    bool canceled = cancelReq_ == id;
    bool paused = !canceled && (pauseReq_ == id || stoppedByUser);
    DlState final = DlState::Done;
    std::string warning;

    if (canceled) {
        unlink(part.c_str());
        final = DlState::Canceled;
        done = 0;
    } else if (paused) {
        final = DlState::Paused;
    } else if (!err.empty()) {
        final = DlState::Failed;
    } else if (total >= 0 && done != total) {
        final = DlState::Failed;
        err = "Файл загружен не полностью (" + FormatBytes(done) + " из " + FormatBytes(total) + ")";
    } else {
        if (!t.sha256.empty()) {
            {
                std::lock_guard<std::mutex> lk(mu_);
                if (auto* p = Find(id)) p->state = DlState::Verifying;
            }
            std::string got = Sha256File(part);
            if (got != t.sha256) {
                final = DlState::Failed;
                err = got.empty() ? "Не удалось прочитать файл для проверки" : "SHA-256 не совпадает — файл повреждён";
                std::lock_guard<std::mutex> lk(mu_);
                if (auto* p = Find(id)) p->restartFromZero = true;
            }
        }
        if (final == DlState::Done) {
            if (rename(part.c_str(), t.dest.c_str()) != 0) { final = DlState::Failed; err = "Не удалось переименовать файл"; }
            else if (!ReadPkgInfo(t.dest).valid) warning = "Файл загружен, но это не PS4 PKG";
        }
    }

    std::lock_guard<std::mutex> lk(mu_);
    activeId_ = 0;
    if (auto* p = Find(id)) {
        p->state = final;
        p->error = final == DlState::Failed ? err : "";
        p->warning = warning;
        p->done = done;
        p->total = total >= 0 ? total : p->total;
        p->speed = 0;
        if (final == DlState::Done) p->restartFromZero = false;
    }
    Save();
}

void DownloadManager::Save() {
    if (stateFile_.empty()) return;
    using json::Value;
    Value root = Value::MakeObject();
    root.Set("nextId", Value::MakeNumber(nextId_));
    Value arr = Value::MakeArray();
    for (auto& t : tasks_) {
        Value o = Value::MakeObject();
        o.Set("id", Value::MakeNumber(t.id));
        o.Set("url", Value::MakeString(t.url));
        o.Set("title", Value::MakeString(t.title));
        o.Set("cusa", Value::MakeString(t.cusa));
        o.Set("sha256", Value::MakeString(t.sha256));
        o.Set("dest", Value::MakeString(t.dest));
        o.Set("total", Value::MakeNumber((double)t.total));
        o.Set("done", Value::MakeNumber((double)t.done));
        o.Set("state", Value::MakeString(StateKey(t.state)));
        o.Set("error", Value::MakeString(t.error));
        o.Set("warning", Value::MakeString(t.warning));
        o.Set("restartFromZero", Value::MakeBool(t.restartFromZero));
        arr.Push(std::move(o));
    }
    root.Set("tasks", std::move(arr));
    WriteAtomic(stateFile_, json::Serialize(root));
}

void DownloadManager::Load() {
    std::string text;
    if (stateFile_.empty() || !ReadAll(stateFile_, text)) return;
    auto r = json::Parse(text);
    if (!r.ok) return;
    nextId_ = (int)r.value["nextId"].AsNumber(1);
    for (auto& o : r.value["tasks"].Items()) {
        DownloadTask t;
        t.id = (int)o["id"].AsNumber();
        t.url = o["url"].AsString();
        t.title = o["title"].AsString();
        t.cusa = o["cusa"].AsString();
        t.sha256 = o["sha256"].AsString();
        t.dest = o["dest"].AsString();
        t.total = (int64_t)o["total"].AsNumber(-1);
        t.done = (int64_t)o["done"].AsNumber();
        t.state = StateFromKey(o["state"].AsString());
        t.error = o["error"].AsString();
        t.warning = o["warning"].AsString();
        t.restartFromZero = o["restartFromZero"].AsBool();
        if (t.state == DlState::Paused || t.state == DlState::Failed) {
            int64_t have = FileSize(t.dest + ".part");
            t.done = have > 0 ? have : 0;
        }
        if (t.id <= 0 || t.url.empty() || t.dest.empty()) continue;
        if (t.id >= nextId_) nextId_ = t.id + 1;
        tasks_.push_back(t);
    }
}

std::string FormatBytes(int64_t b) {
    char buf[32];
    if (b < 0) return "?";
    if (b >= (1LL << 30)) snprintf(buf, sizeof buf, "%.2f ГБ", b / (double)(1LL << 30));
    else if (b >= (1LL << 20)) snprintf(buf, sizeof buf, "%.1f МБ", b / (double)(1LL << 20));
    else if (b >= 1024) snprintf(buf, sizeof buf, "%.0f КБ", b / 1024.0);
    else snprintf(buf, sizeof buf, "%lld Б", (long long)b);
    return buf;
}

std::string FormatDuration(int64_t s) {
    if (s < 0) return "—";
    char buf[32];
    if (s >= 3600) snprintf(buf, sizeof buf, "%lld ч %02lld мин", (long long)(s / 3600), (long long)(s % 3600 / 60));
    else if (s >= 60) snprintf(buf, sizeof buf, "%lld мин %02lld с", (long long)(s / 60), (long long)(s % 60));
    else snprintf(buf, sizeof buf, "%lld с", (long long)s);
    return buf;
}

}  // namespace nexus
