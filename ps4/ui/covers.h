#pragma once
// Обложки: загрузка (http(s) или локальный файл) и декодирование в фоне, кэш на диске и в памяти.
#include <SDL2/SDL.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../core/downloads.h"

namespace nexus {

class CoverCache {
public:
    CoverCache(HttpTransport* http, std::string cacheDir, int cardW, int cardH, int bigW, int bigH);
    ~CoverCache();
    // nullptr, пока обложка не готова или её нет. Запрос ставится в очередь автоматически.
    SDL_Surface* Card(const std::string& url);
    SDL_Surface* Big(const std::string& url);

private:
    struct Decoded {
        std::vector<uint32_t> card, big;
        bool failed = false;
    };
    SDL_Surface* Get(const std::string& url, bool big);
    void Worker();
    bool Fetch(const std::string& url, std::string& bytes);

    HttpTransport* http_;
    std::string dir_;
    int cw_, ch_, bw_, bh_;
    std::mutex mu_;
    std::condition_variable cv_;
    std::deque<std::string> queue_;
    std::map<std::string, Decoded> ready_;       // заполняется фоновым потоком
    std::map<std::string, SDL_Surface*> cards_, bigs_;
    std::map<std::string, bool> requested_;
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace nexus
