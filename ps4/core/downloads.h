#pragma once
// Менеджер HTTP/HTTPS-загрузок: очередь, пауза/продолжение (HTTP Range), отмена, скорость,
// проверка SHA-256, сохранение состояния между запусками. Сеть — через интерфейс HttpTransport.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nexus {

class HttpTransport {
public:
    virtual ~HttpTransport() = default;
    // GET url; rangeFrom > 0 — запрос "Range: bytes=rangeFrom-".
    // onStart(status, contentLength или -1) и onData вызываются из потока загрузки; false — прервать.
    // Возвращает пустую строку при успехе (дочитали до конца) или текст ошибки.
    virtual std::string Get(const std::string& url, int64_t rangeFrom,
                            const std::function<bool(int status, int64_t contentLength)>& onStart,
                            const std::function<bool(const uint8_t* data, size_t len)>& onData) = 0;
};

enum class DlState { Queued, Running, Paused, Verifying, Done, Failed, Canceled };
const char* RuLabel(DlState s);

struct DownloadTask {
    int id = 0;
    std::string url, title, cusa, sha256;
    std::string dest;          // итоговый файл; во время загрузки пишется dest + ".part"
    int64_t total = -1;        // -1 — размер неизвестен
    int64_t done = 0;
    DlState state = DlState::Queued;
    std::string error;
    std::string warning;       // например, «файл не похож на PKG»
    double speed = 0;          // байт/с (сглаженная)
    bool restartFromZero = false;
};

class DownloadManager {
public:
    // dir — папка для файлов; stateFile — JSON с очередью (может отсутствовать).
    DownloadManager(HttpTransport* http, std::string dir, std::string stateFile);
    ~DownloadManager();

    int Add(const std::string& url, const std::string& title, const std::string& cusa, const std::string& sha256);
    void Pause(int id);
    void Resume(int id);    // для Paused/Failed — продолжить (или начать заново, если файл был испорчен)
    void Cancel(int id);    // удаляет недокачанный файл
    void Remove(int id);    // убирает из списка завершённую/отменённую/ошибочную запись (файл не трогает)
    std::vector<DownloadTask> Snapshot() const;

    void StartWorker();
    void StopWorker();
    bool RunOnce();          // обработать одну задачу из очереди синхронно (для тестов); false — очередь пуста

    // Свободное место в папке загрузок, байт; -1 — неизвестно. Можно подменить в тестах.
    std::function<int64_t(const std::string& dir)> freeSpace;

private:
    void Process(int id);
    void Save();             // вызывать под mu_
    void Load();
    DownloadTask* Find(int id);
    std::string MakeDest(const std::string& url, const std::string& cusa);

    HttpTransport* http_;
    std::string dir_, stateFile_;
    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::vector<DownloadTask> tasks_;
    int nextId_ = 1;
    int activeId_ = 0;
    std::atomic<int> pauseReq_{0}, cancelReq_{0};
    std::thread worker_;
    bool stop_ = false;
};

std::string FormatBytes(int64_t bytes);
std::string FormatDuration(int64_t seconds);

}  // namespace nexus
