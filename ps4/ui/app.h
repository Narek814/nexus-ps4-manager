#pragma once
// Приложение: состояние, обработка геймпада, отрисовка всех разделов. Платформонезависимо.
#include <SDL2/SDL.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../core/catalog.h"
#include "../core/downloads.h"
#include "../core/library.h"
#include "covers.h"
#include "font.h"
#include "platform.h"

namespace nexus {

enum class Btn { Up, Down, Left, Right, Cross, Circle, Square, Triangle, L1, R1, L2, R2, Options };

constexpr int kScreenW = 1920, kScreenH = 1080;

class App {
public:
    explicit App(Platform* platform);
    ~App();
    // fontsDir — папка с DejaVuSans.ttf и DejaVuSans-Bold.ttf.
    bool Init(FT_Library ft, const std::string& fontsDir, std::string* error);
    void Press(Btn b);
    void Release(Btn b);
    void Tick(uint32_t nowMs);  // автоповтор крестовины, фоновые задачи
    void Render(SDL_Surface* s);

    // Для отладки/скриншотов.
    int Section() const { return section_; }

private:
    enum SectionId { kHome, kCatalog, kRuVoice, kRuSubs, kLibrary, kDownloads, kSettings, kSectionCount };

    struct Grid {
        Query query;
        bool lockVoice = false, lockSubs = false;
        std::vector<const Game*> items;
        int cursor = 0, scroll = 0;
    };

    struct MenuItem {
        std::string label;
        std::function<void()> action;
        bool enabled = true;
    };
    struct Menu {
        std::string title;
        std::vector<MenuItem> items;
        int cursor = 0;
    };

    struct Keyboard {
        bool open = false;
        std::vector<uint32_t> text;
        int layout = 0;  // 0 — русская, 1 — латиница
        int row = 0, col = 0;
        std::function<void(const std::string&)> done;
    };

    struct Job {  // фоновая операция (проверка SHA-256 и т. п.)
        std::string title;
        std::atomic<double> progress{0};
        std::atomic<bool> finished{false};
        std::string result;
        std::thread thread;
    };

    // Данные
    void LoadCatalogs();
    void RescanLibrary();
    void SaveUserMarks();
    void SaveSettings();
    void LoadSettings();
    void RefreshGrid(Grid& g);
    Grid* CurrentGrid();
    const Game* SelectedGame();

    // Ввод
    void PressGrid(Grid& g, Btn b);
    void PressHome(Btn b);
    void PressDetails(Btn b);
    void PressList(Btn b);
    void PressKeyboard(Btn b);
    void PressMenu(Btn b);
    void OpenDetails(const Game* g);
    void OpenFilters(Grid& g);
    void OpenLibraryActions(const LocalPkg& p);
    void OpenDownloadActions(const DownloadTask& t);
    void OpenSettingsAction(int index);
    void StartDownload(const Game& g, const Edition& e, const DownloadLink& l);
    void Install(const std::string& path, const std::string& title);
    void VerifyFile(const std::string& path, const std::string& expectedSha, const std::string& title);
    void Toast(const std::string& text, bool error = false);
    void Message(const std::string& title, const std::string& text);
    void Confirm(const std::string& title, const std::string& yesLabel, std::function<void()> yes);

    // Отрисовка
    void DrawSidebar(SDL_Surface* s);
    void DrawHome(SDL_Surface* s);
    void DrawGrid(SDL_Surface* s, Grid& g, const char* title);
    void DrawCard(SDL_Surface* s, const Game& g, int x, int y, bool focused, bool compact = false);
    void DrawDetails(SDL_Surface* s);
    void DrawLibrary(SDL_Surface* s);
    void DrawDownloads(SDL_Surface* s);
    void DrawSettings(SDL_Surface* s);
    void DrawMenu(SDL_Surface* s);
    void DrawKeyboard(SDL_Surface* s);
    void DrawHints(SDL_Surface* s, const std::string& hints);
    void DrawToast(SDL_Surface* s);
    void DrawJob(SDL_Surface* s);
    void DrawStatusBadge(SDL_Surface* s, int x, int y, const char* label, VerificationStatus st);
    int DrawStatusLine(SDL_Surface* s, int x, int y, const std::string& name, VerificationStatus st);

    Platform* p_;
    Font title_, h2_, body_, small_, tiny_;
    Catalog catalog_;
    bool demo_ = false;
    std::vector<std::string> catalogFiles_, catalogErrors_;
    std::vector<LocalPkg> library_;
    std::unique_ptr<DownloadManager> downloads_;
    std::unique_ptr<CoverCache> covers_;
    bool insecureHttps_ = false;

    int section_ = kHome;
    Grid grids_[3];
    int homeRow_ = 0, homeCol_[2] = {0, 0};
    std::vector<const Game*> homeRows_[2];
    int listCursor_[kSectionCount] = {};
    int listScroll_[kSectionCount] = {};

    const Game* details_ = nullptr;
    int detailsEdition_ = 0, detailsAction_ = 0;
    std::vector<MenuItem> detailsActions_;
    void BuildDetailsActions();

    std::vector<Menu> menus_;  // стек модальных меню
    Keyboard kb_;
    std::unique_ptr<Job> job_;

    std::string toast_;
    bool toastError_ = false;
    uint32_t toastUntil_ = 0, now_ = 0;

    int heldDir_ = -1;
    uint32_t heldSince_ = 0, lastRepeat_ = 0;
    uint32_t lastDownloadsCheck_ = 0;
    std::vector<int> knownDone_;
};

}  // namespace nexus
