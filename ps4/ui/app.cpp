#include "app.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "../core/localization.h"
#include "../core/sha256.h"

namespace nexus {

// ---------- Палитра ----------
static const uint32_t kBg = 0xFF0E141B, kSidebar = 0xFF0A0F14, kSurface = 0xFF16202B, kSurfaceHi = 0xFF1E2B39;
static const uint32_t kBorder = 0xFF243142, kAccent = 0xFF2F7BFF, kGreen = 0xFF3FB950, kGray = 0xFF4B5563, kRed = 0xFFD94A4A;
static const uint32_t kYellow = 0xFFD29922, kShade = 0xFF070B10;
static const SDL_Color cText{230, 237, 243, 255}, cDim{139, 152, 169, 255}, cWhite{255, 255, 255, 255};
static const SDL_Color cAccent{88, 156, 255, 255}, cGreen{86, 211, 100, 255}, cRed{248, 113, 113, 255}, cYellow{227, 179, 65, 255};

static const int kSideW = 360, kContentX = 400, kContentW = 1480;
static const int kCols = 6, kCardW = 220, kCoverH = 280, kCardH = 364, kGapX = 32, kGapY = 28, kGridTop = 210, kGridRows = 2;
static const int kBigW = 360, kBigH = 460;

static const char* kSectionNames[] = {"Главная", "Каталог игр", "Русская озвучка", "Русские субтитры", "Моя библиотека", "Загрузки", "Настройки"};

static void Fill(SDL_Surface* s, int x, int y, int w, int h, uint32_t c) {
    SDL_Rect r{x, y, w, h};
    SDL_FillRect(s, &r, c);
}

static void Frame(SDL_Surface* s, int x, int y, int w, int h, uint32_t c, int t = 3) {
    Fill(s, x, y, w, t, c);
    Fill(s, x, y + h - t, w, t, c);
    Fill(s, x, y, t, h, c);
    Fill(s, x + w - t, y, t, h, c);
}

static uint32_t StatusColor(VerificationStatus st) {
    return st == VerificationStatus::Confirmed ? kGreen : st == VerificationStatus::Absent ? kRed : kGray;
}

static std::string ReadText(const std::string& path) {
    std::string s;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

static bool WriteText(const std::string& path, const std::string& data) {
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fclose(f) == 0 && ok;
    return ok && rename(tmp.c_str(), path.c_str()) == 0;
}

static std::vector<std::string> ListJson(const std::string& dir) {
    std::vector<std::string> out;
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) {
        std::string n = e->d_name;
        if (n.size() > 5 && n[0] != '.' && n.compare(n.size() - 5, 5, ".json") == 0) out.push_back(dir + "/" + n);
    }
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}

static std::string BaseName(const std::string& p) { return p.substr(p.find_last_of('/') + 1); }

// ---------- Жизненный цикл ----------
App::App(Platform* platform) : p_(platform) {}

App::~App() {
    if (job_ && job_->thread.joinable()) job_->thread.join();
    if (downloads_) downloads_->StopWorker();
}

bool App::Init(FT_Library ft, const std::string& fontsDir, std::string* error) {
    const std::string reg = fontsDir + "/DejaVuSans.ttf", bold = fontsDir + "/DejaVuSans-Bold.ttf";
    if (!title_.Load(ft, bold, 40) || !h2_.Load(ft, bold, 30) || !body_.Load(ft, reg, 26) || !small_.Load(ft, reg, 22) ||
        !tiny_.Load(ft, reg, 19)) {
        if (error) *error = "Не удалось загрузить шрифты из " + fontsDir;
        return false;
    }
    mkdir(p_->DataDir().c_str(), 0777);
    mkdir((p_->DataDir() + "/catalog").c_str(), 0777);
    LoadSettings();
    p_->SetInsecureHttps(insecureHttps_);
    downloads_.reset(new DownloadManager(p_->Http(), p_->LibraryDirs().front().path, p_->DataDir() + "/downloads.json"));
    downloads_->StartWorker();
    for (auto& t : downloads_->Snapshot())
        if (t.state == DlState::Done) knownDone_.push_back(t.id);
    covers_.reset(new CoverCache(p_->Http(), p_->DataDir() + "/covers", kCardW, kCoverH, kBigW, kBigH));

    grids_[0].query = Query{};
    grids_[1].query.ruVoiceOnly = true;
    grids_[1].lockVoice = true;
    grids_[2].query.ruSubtitlesOnly = true;
    grids_[2].lockSubs = true;
    LoadCatalogs();
    RescanLibrary();
    return true;
}

void App::LoadSettings() {
    auto r = json::Parse(ReadText(p_->DataDir() + "/settings.json"));
    if (r.ok) insecureHttps_ = r.value["insecureHttps"].AsBool();
}

void App::SaveSettings() {
    json::Value v = json::Value::MakeObject();
    v.Set("insecureHttps", json::Value::MakeBool(insecureHttps_));
    WriteText(p_->DataDir() + "/settings.json", json::Serialize(v));
}

void App::LoadCatalogs() {
    catalog_ = Catalog();
    catalogFiles_.clear();
    catalogErrors_.clear();
    demo_ = false;
    for (auto& dir : p_->CatalogDirs()) {
        for (auto& file : ListJson(dir)) {
            auto rep = catalog_.LoadJson(ReadText(file), BaseName(file));
            if (!rep.ok) { catalogErrors_.push_back(BaseName(file) + ": " + rep.fatal); continue; }
            catalogFiles_.push_back(file + " — игр: " + std::to_string(rep.games));
            for (auto& e : rep.errors) catalogErrors_.push_back(BaseName(file) + ": " + e);
        }
    }
    if (catalog_.Size() == 0) {
        auto rep = catalog_.LoadJson(ReadText(p_->AppDir() + "/assets/demo-catalog.json"), "demo");
        demo_ = rep.ok && catalog_.Size() > 0;
    }
    // Ручные отметки пользователя — последними, чтобы ссылаться на уже загруженные издания.
    std::string marks = ReadText(p_->DataDir() + "/user-marks.json");
    if (!marks.empty()) catalog_.LoadJson(marks, "user");

    for (auto& g : grids_) RefreshGrid(g);
    Query voice;
    voice.ruVoiceOnly = true;
    homeRows_[0] = catalog_.Search(voice);
    Query recent;
    recent.sort = SortOrder::YearDesc;
    homeRows_[1] = catalog_.Search(recent);
    for (auto& r : homeRows_)
        if (r.size() > 12) r.resize(12);
    details_ = nullptr;
}

void App::RefreshGrid(Grid& g) {
    g.items = catalog_.Search(g.query);
    if (g.cursor >= (int)g.items.size()) g.cursor = std::max(0, (int)g.items.size() - 1);
    g.scroll = std::min(g.scroll, g.cursor / kCols);
}

void App::RescanLibrary() { library_ = ScanLibrary(p_->LibraryDirs(), 2); }

void App::SaveUserMarks() {
    if (!WriteText(p_->DataDir() + "/user-marks.json", json::Serialize(catalog_.ToJson(true))))
        Toast("Не удалось сохранить отметки", true);
}

App::Grid* App::CurrentGrid() {
    if (section_ == kCatalog) return &grids_[0];
    if (section_ == kRuVoice) return &grids_[1];
    if (section_ == kRuSubs) return &grids_[2];
    return nullptr;
}

void App::Toast(const std::string& text, bool error) {
    toast_ = text;
    toastError_ = error;
    toastUntil_ = now_ + 3500;
}

void App::Message(const std::string& title, const std::string& text) {
    Menu m;
    m.title = title + "\n" + text;
    m.items.push_back({"OK", [this] { menus_.pop_back(); }});
    menus_.push_back(m);
}

void App::Confirm(const std::string& title, const std::string& yesLabel, std::function<void()> yes) {
    Menu m;
    m.title = title;
    m.items.push_back({yesLabel, [this, yes] { menus_.pop_back(); yes(); }});
    m.items.push_back({"Отмена", [this] { menus_.pop_back(); }});
    m.cursor = 1;  // безопасный вариант по умолчанию
    menus_.push_back(m);
}

// ---------- Ввод ----------
static bool IsDir(Btn b) { return b == Btn::Up || b == Btn::Down || b == Btn::Left || b == Btn::Right; }

void App::Press(Btn b) {
    if (IsDir(b)) {
        heldDir_ = (int)b;
        heldSince_ = lastRepeat_ = now_;
    }
    if (job_) return;  // во время фоновой операции ввод блокируется
    if (kb_.open) return PressKeyboard(b);
    if (!menus_.empty()) return PressMenu(b);
    if (details_) return PressDetails(b);

    if (b == Btn::L1 || b == Btn::R1) {
        section_ = (section_ + (b == Btn::R1 ? 1 : kSectionCount - 1)) % kSectionCount;
        if (section_ == kLibrary) RescanLibrary();
        return;
    }
    if (section_ == kHome) return PressHome(b);
    if (Grid* g = CurrentGrid()) return PressGrid(*g, b);
    PressList(b);
}

void App::Release(Btn b) {
    if ((int)b == heldDir_) heldDir_ = -1;
}

void App::Tick(uint32_t nowMs) {
    now_ = nowMs;
    if (heldDir_ >= 0 && now_ - heldSince_ > 400 && now_ - lastRepeat_ > 90) {
        lastRepeat_ = now_;
        int held = heldDir_;
        Press((Btn)held);
        heldDir_ = held;
        heldSince_ = now_ - 401;
    }
    if (job_ && job_->finished) {
        job_->thread.join();
        std::string title = job_->title, result = job_->result;
        job_.reset();
        Message(title, result);
    }
    if (now_ - lastDownloadsCheck_ > 1000) {
        lastDownloadsCheck_ = now_;
        bool rescan = false;
        for (auto& t : downloads_->Snapshot()) {
            if (t.state != DlState::Done || std::find(knownDone_.begin(), knownDone_.end(), t.id) != knownDone_.end()) continue;
            knownDone_.push_back(t.id);
            Toast("Загрузка завершена: " + t.title);
            rescan = true;
        }
        if (rescan) RescanLibrary();
    }
}

void App::PressHome(Btn b) {
    auto& row = homeRows_[homeRow_];
    int& col = homeCol_[homeRow_];
    switch (b) {
        case Btn::Up: homeRow_ = 0; break;
        case Btn::Down: homeRow_ = 1; break;
        case Btn::Left: col = std::max(0, col - 1); break;
        case Btn::Right: col = std::min((int)row.size() - 1, col + 1); break;
        case Btn::Cross:
            if (col >= 0 && col < (int)row.size()) OpenDetails(row[(size_t)col]);
            break;
        default: break;
    }
    if (homeCol_[homeRow_] < 0) homeCol_[homeRow_] = 0;
}

void App::PressGrid(Grid& g, Btn b) {
    const int n = (int)g.items.size();
    switch (b) {
        case Btn::Left: if (g.cursor % kCols > 0) g.cursor--; break;
        case Btn::Right: if (g.cursor % kCols < kCols - 1 && g.cursor + 1 < n) g.cursor++; break;
        case Btn::Up: if (g.cursor >= kCols) g.cursor -= kCols; break;
        case Btn::Down: if (g.cursor + kCols < n) g.cursor += kCols; else if (g.cursor / kCols < (n - 1) / kCols) g.cursor = n - 1; break;
        case Btn::Cross: if (g.cursor < n) OpenDetails(g.items[(size_t)g.cursor]); break;
        case Btn::Square: OpenFilters(g); break;
        case Btn::Triangle:
            kb_ = Keyboard{};
            kb_.open = true;
            kb_.text = DecodeUtf8(g.query.text);
            kb_.done = [this, &g](const std::string& text) {
                g.query.text = text;
                g.cursor = g.scroll = 0;
                RefreshGrid(g);
            };
            break;
        case Btn::Circle:
            if (!g.query.text.empty()) { g.query.text.clear(); g.cursor = g.scroll = 0; RefreshGrid(g); }
            break;
        default: break;
    }
    const int row = g.cursor / kCols;
    if (row < g.scroll) g.scroll = row;
    if (row >= g.scroll + kGridRows) g.scroll = row - kGridRows + 1;
}

void App::OpenFilters(Grid& g) {
    static const Region kRegions[] = {Region::Unknown, Region::Europe, Region::America, Region::Asia, Region::Japan, Region::Russia};
    static const char* kSortNames[] = {"По названию", "Сначала новые", "Сначала старые"};
    auto build = [this, &g](int cursor) {
        Menu m;
        m.title = "Фильтры и сортировка";
        auto rebuild = [this, &g](int c) {
            menus_.pop_back();
            g.cursor = g.scroll = 0;
            RefreshGrid(g);
            OpenFilters(g);
            menus_.back().cursor = c;
        };
        m.items.push_back({std::string("Сортировка: ") + kSortNames[(int)g.query.sort], [&g, rebuild] {
            g.query.sort = (SortOrder)(((int)g.query.sort + 1) % 3);
            rebuild(0);
        }});
        int ri = 0;
        for (int i = 0; i < 6; i++) if (kRegions[i] == g.query.region) ri = i;
        m.items.push_back({std::string("Регион: ") + (ri == 0 ? "все" : RuLabel(g.query.region)), [&g, ri, rebuild] {
            g.query.region = kRegions[(ri + 1) % 6];
            rebuild(1);
        }});
        auto genres = catalog_.Genres();
        m.items.push_back({"Жанр: " + (g.query.genre.empty() ? std::string("все") : g.query.genre), [&g, genres, rebuild] {
            auto it = std::find(genres.begin(), genres.end(), g.query.genre);
            if (g.query.genre.empty()) g.query.genre = genres.empty() ? "" : genres[0];
            else if (it == genres.end() || it + 1 == genres.end()) g.query.genre.clear();
            else g.query.genre = *(it + 1);
            rebuild(2);
        }});
        MenuItem v{std::string("Только с русской озвучкой: ") + (g.query.ruVoiceOnly ? "да" : "нет"), [&g, rebuild] {
            g.query.ruVoiceOnly = !g.query.ruVoiceOnly;
            rebuild(3);
        }};
        v.enabled = !g.lockVoice;
        m.items.push_back(v);
        MenuItem s{std::string("Только с русскими субтитрами: ") + (g.query.ruSubtitlesOnly ? "да" : "нет"), [&g, rebuild] {
            g.query.ruSubtitlesOnly = !g.query.ruSubtitlesOnly;
            rebuild(4);
        }};
        s.enabled = !g.lockSubs;
        m.items.push_back(s);
        m.items.push_back({"Сбросить", [&g, rebuild] {
            g.query.sort = SortOrder::Title;
            g.query.region = Region::Unknown;
            g.query.genre.clear();
            g.query.text.clear();
            if (!g.lockVoice) g.query.ruVoiceOnly = false;
            if (!g.lockSubs) g.query.ruSubtitlesOnly = false;
            rebuild(5);
        }});
        m.items.push_back({"Готово", [this] { menus_.pop_back(); }});
        m.cursor = cursor;
        menus_.push_back(m);
    };
    build(0);
}

void App::OpenDetails(const Game* g) {
    if (!g) return;
    details_ = g;
    detailsEdition_ = 0;
    detailsAction_ = 0;
    BuildDetailsActions();
}

void App::BuildDetailsActions() {
    detailsActions_.clear();
    if (!details_ || details_->editions.empty()) return;
    const Game* g = details_;
    const Edition& e = g->editions[(size_t)std::min(detailsEdition_, (int)g->editions.size() - 1)];
    for (auto& l : e.downloads) {
        std::string label = "Скачать: " + (l.label.empty() ? BaseName(l.url) : l.label);
        if (l.sizeBytes) label += " (" + FormatBytes(*l.sizeBytes) + ")";
        detailsActions_.push_back({label, [this, g, &e, &l] { StartDownload(*g, e, l); }});
    }
    for (auto& p : library_) {
        if (!p.info.valid || p.info.titleId != e.cusa) continue;
        std::string path = p.path, title = g->title;
        detailsActions_.push_back({"Установить: " + p.fileName + " (" + p.location + ")", [this, path, title] { Install(path, title); }});
    }
    struct Mark { const char* label; LanguageAspect a; bool present; };
    static const Mark kMarks[] = {
        {"Я проверил: русская озвучка ЕСТЬ", LanguageAspect::Voice, true},
        {"Я проверил: русской озвучки НЕТ", LanguageAspect::Voice, false},
        {"Я проверил: русские субтитры ЕСТЬ", LanguageAspect::Subtitles, true},
        {"Я проверил: русских субтитров НЕТ", LanguageAspect::Subtitles, false},
        {"Я проверил: русский интерфейс ЕСТЬ", LanguageAspect::Interface, true},
    };
    std::string cusa = e.cusa;
    for (auto& mk : kMarks) {
        Mark m = mk;
        detailsActions_.push_back({m.label, [this, cusa, m] {
            catalog_.SetUserVerified(cusa, "ru", m.a, m.present, p_->NowIso());
            SaveUserMarks();
            for (auto& gr : grids_) RefreshGrid(gr);
            Toast(std::string("Отмечено для ") + cusa + ": " + RuLabel(m.a) + (m.present ? " — есть" : " — нет"));
            BuildDetailsActions();
        }});
    }
    if (detailsAction_ >= (int)detailsActions_.size()) detailsAction_ = 0;
}

void App::PressDetails(Btn b) {
    const int editions = (int)details_->editions.size();
    switch (b) {
        case Btn::Circle: details_ = nullptr; return;
        case Btn::Left: case Btn::L1:
            if (editions > 1) { detailsEdition_ = (detailsEdition_ + editions - 1) % editions; detailsAction_ = 0; BuildDetailsActions(); }
            break;
        case Btn::Right: case Btn::R1:
            if (editions > 1) { detailsEdition_ = (detailsEdition_ + 1) % editions; detailsAction_ = 0; BuildDetailsActions(); }
            break;
        case Btn::Up: if (detailsAction_ > 0) detailsAction_--; break;
        case Btn::Down: if (detailsAction_ + 1 < (int)detailsActions_.size()) detailsAction_++; break;
        case Btn::Cross:
            if (detailsAction_ < (int)detailsActions_.size()) {
                auto act = detailsActions_[(size_t)detailsAction_].action;
                act();
            }
            break;
        default: break;
    }
}

void App::PressList(Btn b) {
    int& cur = listCursor_[section_];
    int n = 0;
    std::vector<DownloadTask> tasks;
    if (section_ == kLibrary) n = (int)library_.size();
    else if (section_ == kDownloads) { tasks = downloads_->Snapshot(); n = (int)tasks.size(); }
    else if (section_ == kSettings) n = 3;
    switch (b) {
        case Btn::Up: if (cur > 0) cur--; break;
        case Btn::Down: if (cur + 1 < n) cur++; break;
        case Btn::Cross:
            if (cur >= n) break;
            if (section_ == kLibrary) OpenLibraryActions(library_[(size_t)cur]);
            else if (section_ == kDownloads) OpenDownloadActions(tasks[(size_t)cur]);
            else if (section_ == kSettings) OpenSettingsAction(cur);
            break;
        case Btn::Square:
            if (section_ == kLibrary) { RescanLibrary(); Toast("Найдено PKG: " + std::to_string(library_.size())); }
            break;
        default: break;
    }
    if (cur >= n) cur = std::max(0, n - 1);
}

void App::OpenLibraryActions(const LocalPkg& p) {
    Menu m;
    m.title = p.fileName;
    std::string path = p.path, name = p.fileName;
    const Game* g = p.info.valid ? catalog_.FindByCusa(p.info.titleId) : nullptr;
    std::string title = g ? g->title : name;
    std::string sha;
    if (g)
        for (auto& e : g->editions)
            for (auto& l : e.downloads)
                if (!l.sha256.empty() && l.sizeBytes && *l.sizeBytes == p.size) sha = l.sha256;
    MenuItem inst{"Установить на PS4", [this, path, title] { menus_.pop_back(); Install(path, title); }};
    inst.enabled = p.info.valid;
    m.items.push_back(inst);
    m.items.push_back({sha.empty() ? "Посчитать SHA-256" : "Проверить целостность (SHA-256)", [this, path, sha, name] {
        menus_.pop_back();
        VerifyFile(path, sha, name);
    }});
    if (g) m.items.push_back({"Открыть в каталоге", [this, g] { menus_.pop_back(); OpenDetails(g); }});
    if (p.deletable) {
        m.items.push_back({"Удалить файл", [this, path, name] {
            menus_.pop_back();
            Confirm("Удалить " + name + "?\nФайл будет удалён из папки загрузок.", "Удалить", [this, path] {
                auto err = DeleteLocalPkg(p_->LibraryDirs(), path);
                if (err.empty()) Toast("Файл удалён"); else Toast(err, true);
                RescanLibrary();
            });
        }});
    }
    m.items.push_back({"Закрыть", [this] { menus_.pop_back(); }});
    menus_.push_back(m);
}

void App::OpenDownloadActions(const DownloadTask& t) {
    Menu m;
    m.title = t.title;
    int id = t.id;
    if (t.state == DlState::Running || t.state == DlState::Queued)
        m.items.push_back({"Пауза", [this, id] { menus_.pop_back(); downloads_->Pause(id); }});
    if (t.state == DlState::Paused || t.state == DlState::Failed)
        m.items.push_back({t.restartFromZero ? "Загрузить заново" : "Продолжить", [this, id] { menus_.pop_back(); downloads_->Resume(id); }});
    if (t.state == DlState::Done) {
        std::string path = t.dest, title = t.title;
        m.items.push_back({"Установить на PS4", [this, path, title] { menus_.pop_back(); Install(path, title); }});
    }
    if (t.state != DlState::Done && t.state != DlState::Canceled)
        m.items.push_back({"Отменить загрузку", [this, id] {
            menus_.pop_back();
            Confirm("Отменить загрузку?\nНедокачанный файл будет удалён.", "Отменить загрузку", [this, id] { downloads_->Cancel(id); });
        }});
    if (t.state == DlState::Done || t.state == DlState::Canceled || t.state == DlState::Failed)
        m.items.push_back({"Убрать из списка", [this, id] { menus_.pop_back(); downloads_->Remove(id); }});
    m.items.push_back({"Закрыть", [this] { menus_.pop_back(); }});
    menus_.push_back(m);
}

void App::OpenSettingsAction(int index) {
    if (index == 0) {
        LoadCatalogs();
        RescanLibrary();
        Toast("Каталог: " + std::to_string(catalog_.Size()) + " игр, PKG: " + std::to_string(library_.size()));
    } else if (index == 1) {
        if (!insecureHttps_) {
            Confirm("Разрешить HTTPS без проверки сертификата?\nНужно, если сервер с вашими файлами использует сертификат, которого нет в PS4. "
                    "Целостность файлов при этом проверяйте по SHA-256.", "Разрешить", [this] {
                insecureHttps_ = true;
                p_->SetInsecureHttps(true);
                SaveSettings();
            });
        } else {
            insecureHttps_ = false;
            p_->SetInsecureHttps(false);
            SaveSettings();
        }
    } else if (index == 2) {
        std::string dir = p_->ExportDir();
        if (dir.empty()) { Message("USB не найден", "Подключите флешку и попробуйте снова."); return; }
        mkdir(dir.c_str(), 0777);
        std::string path = dir + "/user-marks.json";
        if (WriteText(path, json::Serialize(catalog_.ToJson(true)))) Message("Отметки сохранены", path);
        else Message("Ошибка", "Не удалось записать " + path);
    }
}

void App::StartDownload(const Game& g, const Edition& e, const DownloadLink& l) {
    for (auto& t : downloads_->Snapshot())
        if (t.url == l.url && t.state != DlState::Canceled && t.state != DlState::Done) {
            Toast("Эта загрузка уже в списке");
            return;
        }
    downloads_->Add(l.url, g.title, e.cusa, l.sha256);
    Toast("Добавлено в загрузки: " + g.title);
}

void App::Install(const std::string& path, const std::string& title) {
    PkgInfo info = ReadPkgInfo(path);
    if (!info.valid) { Message("Установка невозможна", info.error); return; }
    InstallResult r = p_->Install(path, info, title);
    if (r.ok) Message("Установка начата", r.message.empty() ? "Ход установки виден в «Уведомления → Загрузки» на PS4." : r.message);
    else Message("Ошибка установки", r.message);
}

static bool JobProgress(double v, void* user) {
    static_cast<std::atomic<double>*>(user)->store(v);
    return true;
}

void App::VerifyFile(const std::string& path, const std::string& expected, const std::string& title) {
    job_.reset(new Job);
    job_->title = "SHA-256: " + title;
    Job* j = job_.get();
    j->thread = std::thread([j, path, expected] {
        std::string got = Sha256File(path, JobProgress, &j->progress);
        if (got.empty()) j->result = "Не удалось прочитать файл.";
        else if (expected.empty()) j->result = got + "\nЭталонного хэша в каталоге нет — сравните вручную.";
        else if (got == expected) j->result = "Файл цел: хэш совпадает с каталогом.\n" + got;
        else j->result = "ХЭШ НЕ СОВПАДАЕТ — файл повреждён или это другой файл.\nОжидалось: " + expected + "\nПолучено: " + got;
        j->finished = true;
    });
}

static const char* kKbRu[] = {"1234567890", "йцукенгшщзхъ", "фывапролджэ", "ячсмитьбю-."};
static const char* kKbEn[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm-.:"};
static const char* kKbSpecial[] = {"Пробел", "Стереть", "EN / RU", "Готово"};

void App::PressKeyboard(Btn b) {
    const char** rows = kb_.layout == 0 ? kKbRu : kKbEn;
    auto rowLen = [&](int r) { return r == 4 ? 4 : (int)DecodeUtf8(rows[r]).size(); };
    auto finish = [this](bool ok) {
        kb_.open = false;
        if (ok && kb_.done) kb_.done(EncodeUtf8(kb_.text));
    };
    switch (b) {
        case Btn::Up: if (kb_.row > 0) kb_.row--; break;
        case Btn::Down: if (kb_.row < 4) kb_.row++; break;
        case Btn::Left: if (kb_.col > 0) kb_.col--; break;
        case Btn::Right: if (kb_.col + 1 < rowLen(kb_.row)) kb_.col++; break;
        case Btn::Square: if (!kb_.text.empty()) kb_.text.pop_back(); break;
        case Btn::Triangle: kb_.text.push_back(' '); break;
        case Btn::L1: case Btn::R1: kb_.layout ^= 1; break;
        case Btn::Circle: finish(false); return;
        case Btn::Options: finish(true); return;
        case Btn::Cross:
            if (kb_.row == 4) {
                if (kb_.col == 0) kb_.text.push_back(' ');
                else if (kb_.col == 1) { if (!kb_.text.empty()) kb_.text.pop_back(); }
                else if (kb_.col == 2) kb_.layout ^= 1;
                else { finish(true); return; }
            } else if (kb_.text.size() < 60) {
                kb_.text.push_back(DecodeUtf8(rows[kb_.row])[(size_t)kb_.col]);
            }
            break;
        default: break;
    }
    rows = kb_.layout == 0 ? kKbRu : kKbEn;
    kb_.col = std::min(kb_.col, rowLen(kb_.row) - 1);
}

void App::PressMenu(Btn b) {
    Menu& m = menus_.back();
    const int n = (int)m.items.size();
    switch (b) {
        case Btn::Up:
            for (int i = m.cursor - 1; i >= 0; i--) if (m.items[(size_t)i].enabled) { m.cursor = i; break; }
            break;
        case Btn::Down:
            for (int i = m.cursor + 1; i < n; i++) if (m.items[(size_t)i].enabled) { m.cursor = i; break; }
            break;
        case Btn::Cross:
            if (m.cursor < n && m.items[(size_t)m.cursor].enabled) {
                auto act = m.items[(size_t)m.cursor].action;  // копия: действие может изменить стек меню
                act();
            }
            break;
        case Btn::Circle: menus_.pop_back(); break;
        default: break;
    }
}

// ---------- Отрисовка ----------
void App::Render(SDL_Surface* s) {
    SDL_SetClipRect(s, nullptr);
    Fill(s, 0, 0, kScreenW, kScreenH, kBg);
    DrawSidebar(s);
    switch (section_) {
        case kHome: DrawHome(s); break;
        case kCatalog: DrawGrid(s, grids_[0], "Каталог игр"); break;
        case kRuVoice: DrawGrid(s, grids_[1], "Русская озвучка"); break;
        case kRuSubs: DrawGrid(s, grids_[2], "Русские субтитры"); break;
        case kLibrary: DrawLibrary(s); break;
        case kDownloads: DrawDownloads(s); break;
        default: DrawSettings(s); break;
    }
    if (details_) DrawDetails(s);
    if (!menus_.empty()) DrawMenu(s);
    if (kb_.open) DrawKeyboard(s);
    if (job_) DrawJob(s);
    DrawToast(s);
}

void App::DrawSidebar(SDL_Surface* s) {
    Fill(s, 0, 0, kSideW, kScreenH, kSidebar);
    title_.Draw(s, "NEXUS", 40, 40, cAccent);
    small_.Draw(s, "PS4 Manager", 42, 94, cDim);
    for (int i = 0; i < kSectionCount; i++) {
        const int y = 170 + i * 76;
        const bool sel = i == section_;
        if (sel) Fill(s, 20, y - 12, kSideW - 40, 62, kAccent);
        body_.Draw(s, kSectionNames[i], 48, y, sel ? cWhite : cDim);
    }
    int active = 0;
    for (auto& t : downloads_->Snapshot()) active += t.state == DlState::Running || t.state == DlState::Queued;
    if (active) {
        const int y = 170 + kDownloads * 76;
        std::string n = std::to_string(active);
        int w = small_.Measure(n) + 20;
        Fill(s, kSideW - 40 - w - 12, y - 2, w, 34, kYellow);
        small_.Draw(s, n, kSideW - 40 - w - 2, y, SDL_Color{20, 20, 20, 255});
    }
    tiny_.Draw(s, "L1 / R1 — разделы", 40, kScreenH - 60, cDim);
}

void App::DrawHints(SDL_Surface* s, const std::string& hints) {
    Fill(s, kSideW, kScreenH - 64, kScreenW - kSideW, 64, kSidebar);
    small_.Draw(s, hints, kContentX, kScreenH - 48, cDim, kContentW);
}

void App::DrawStatusBadge(SDL_Surface* s, int x, int y, const char* label, VerificationStatus st) {
    int w = tiny_.Measure(label) + 16;
    Fill(s, x, y, w, 30, StatusColor(st));
    tiny_.Draw(s, label, x + 8, y + 3, cWhite);
}

int App::DrawStatusLine(SDL_Surface* s, int x, int y, const std::string& name, VerificationStatus st) {
    small_.Draw(s, name, x, y, cDim);
    Fill(s, x + 300, y + 8, 14, 14, StatusColor(st));
    SDL_Color c = st == VerificationStatus::Confirmed ? cGreen : st == VerificationStatus::Absent ? cRed : cDim;
    small_.Draw(s, RuLabel(st), x + 326, y, c);
    return y + 36;
}

void App::DrawCard(SDL_Surface* s, const Game& g, int x, int y, bool focused, bool compact) {
    const int cardH = compact ? kCoverH + 46 : kCardH;
    Fill(s, x, y, kCardW, cardH, focused ? kSurfaceHi : kSurface);
    std::string cover = g.coverUrl;
    SDL_Surface* img = covers_->Card(cover);
    if (img) {
        SDL_Rect dst{x, y, kCardW, kCoverH};
        SDL_BlitSurface(img, nullptr, s, &dst);
    } else {
        // Заглушка: цвет из названия и инициалы.
        uint32_t h = 2166136261u;
        for (unsigned char c : g.title) h = (h ^ c) * 16777619u;
        uint32_t base = 0xFF000000u | ((0x30 + (h & 0x3F)) << 16) | ((0x30 + ((h >> 8) & 0x3F)) << 8) | (0x50 + ((h >> 16) & 0x5F));
        Fill(s, x, y, kCardW, kCoverH, base);
        auto cps = DecodeUtf8(g.title);
        std::vector<uint32_t> ini;
        bool start = true;
        for (uint32_t c : cps) {
            if (c == ' ') { start = true; continue; }
            if (start && ini.size() < 2 && c != '(') ini.push_back(c);
            start = false;
        }
        std::string in = EncodeUtf8(ini);
        title_.Draw(s, in, x + (kCardW - title_.Measure(in)) / 2, y + kCoverH / 2 - 26, SDL_Color{255, 255, 255, 255});
    }
    small_.Draw(s, g.title, x + 10, y + kCoverH + 8, cText, kCardW - 20);
    if (!compact) {
        std::string meta = (g.releaseYear ? std::to_string(*g.releaseYear) : std::string("—")) + " · " + (g.genre.empty() ? "—" : g.genre);
        tiny_.Draw(s, meta, x + 10, y + kCoverH + 38, cDim, kCardW - 20);
    }
    // Значки: лучший статус среди изданий.
    auto v = BestStatus(g, "ru", LanguageAspect::Voice), sub = BestStatus(g, "ru", LanguageAspect::Subtitles);
    DrawStatusBadge(s, x + 8, y + 8, "RU озв.", v);
    DrawStatusBadge(s, x + 8 + tiny_.Measure("RU озв.") + 24, y + 8, "RU суб.", sub);
    if (focused) Frame(s, x - 4, y - 4, kCardW + 8, cardH + 8, kAccent, 4);
}

void App::DrawHome(SDL_Surface* s) {
    title_.Draw(s, "Главная", kContentX, 40, cText);
    Fill(s, kContentX, 110, kContentW, 120, kSurface);
    int voiceCount = 0;
    for (auto& g : catalog_.Games()) voiceCount += BestStatus(g, "ru", LanguageAspect::Voice) == VerificationStatus::Confirmed;
    int active = 0;
    for (auto& t : downloads_->Snapshot()) active += t.state == DlState::Running || t.state == DlState::Queued;
    body_.Draw(s, "Игр: " + std::to_string(catalog_.Size()) + "    ·    с русской озвучкой (подтверждено): " + std::to_string(voiceCount) +
                      "    ·    PKG: " + std::to_string(library_.size()) + "    ·    загрузок: " + std::to_string(active),
               kContentX + 24, 128, cText, kContentW - 48);
    if (demo_)
        small_.Draw(s, "Каталог пуст — показаны вымышленные демо-записи. Положите свой JSON в /data/nexus/catalog или в папку nexus на USB.",
                    kContentX + 24, 178, cYellow, kContentW - 48);
    else
        small_.Draw(s, "Серый значок — «не подтверждено», а не «нет». Локализация проверяется у каждого издания (CUSA) отдельно.",
                    kContentX + 24, 178, cDim, kContentW - 48);

    const char* rowTitles[] = {"С подтверждённой русской озвучкой", "Новые по году выпуска"};
    for (int r = 0; r < 2; r++) {
        const int y = 250 + r * 384;
        h2_.Draw(s, rowTitles[r], kContentX, y, cText);
        auto& row = homeRows_[r];
        if (row.empty()) { small_.Draw(s, "Пока пусто", kContentX, y + 60, cDim); continue; }
        int col = std::min(homeCol_[r], (int)row.size() - 1);
        int first = std::max(0, col - (kCols - 1));
        for (int i = 0; i < kCols && first + i < (int)row.size(); i++) {
            // На главной — компактные карточки (обложка и название), чтобы поместились два ряда.
            const Game& g = *row[(size_t)(first + i)];
            int x = kContentX + i * (kCardW + kGapX);
            DrawCard(s, g, x, y + 46, homeRow_ == r && first + i == col, true);
        }
    }
    DrawHints(s, "✕ открыть   ↑↓←→ выбор   L1/R1 разделы");
}

void App::DrawGrid(SDL_Surface* s, Grid& g, const char* name) {
    title_.Draw(s, name, kContentX, 40, cText);
    // Строка поиска и фильтров.
    Fill(s, kContentX, 104, 620, 56, kSurface);
    if (g.query.text.empty()) small_.Draw(s, "△ Поиск по названию или CUSA", kContentX + 16, 118, cDim);
    else small_.Draw(s, "Поиск: " + g.query.text, kContentX + 16, 118, cText, 590);
    std::string filters;
    static const char* kSortNames[] = {"по названию", "сначала новые", "сначала старые"};
    filters += std::string("Сортировка: ") + kSortNames[(int)g.query.sort];
    if (g.query.region != Region::Unknown) filters += std::string(" · ") + RuLabel(g.query.region);
    if (!g.query.genre.empty()) filters += " · " + g.query.genre;
    if (g.query.ruVoiceOnly) filters += " · RU озвучка";
    if (g.query.ruSubtitlesOnly) filters += " · RU субтитры";
    small_.Draw(s, filters, kContentX + 650, 118, cDim, kContentW - 650 - 260);
    std::string count = "Найдено: " + std::to_string(g.items.size());
    small_.Draw(s, count, kContentX + kContentW - small_.Measure(count), 118, cDim);

    if (g.items.empty()) {
        body_.Draw(s, "Ничего не найдено", kContentX, kGridTop + 40, cDim);
        if (g.lockVoice || g.lockSubs)
            small_.Draw(s, "Здесь показываются только игры с ПОДТВЕРЖДЁННОЙ локализацией. Отметьте проверенные игры в карточке игры.",
                        kContentX, kGridTop + 90, cDim, kContentW);
    }
    SDL_Rect clip{kContentX - 8, kGridTop - 8, kContentW + 16, kScreenH - 64 - kGridTop};
    SDL_SetClipRect(s, &clip);
    for (int r = 0; r < kGridRows + 1; r++) {
        for (int c = 0; c < kCols; c++) {
            int idx = (g.scroll + r) * kCols + c;
            if (idx >= (int)g.items.size()) break;
            DrawCard(s, *g.items[(size_t)idx], kContentX + c * (kCardW + kGapX), kGridTop + r * (kCardH + kGapY), idx == g.cursor);
        }
    }
    SDL_SetClipRect(s, nullptr);
    DrawHints(s, "✕ открыть   △ поиск   □ фильтры   ○ сбросить поиск   L1/R1 разделы");
}

void App::DrawDetails(SDL_Surface* s) {
    const Game& g = *details_;
    Fill(s, kSideW, 0, kScreenW - kSideW, kScreenH, kShade);
    Fill(s, kSideW + 20, 24, kScreenW - kSideW - 40, kScreenH - 100, kSurface);
    const int x0 = kSideW + 60, y0 = 64;
    if (SDL_Surface* img = covers_->Big(g.coverUrl)) {
        SDL_Rect dst{x0, y0, kBigW, kBigH};
        SDL_BlitSurface(img, nullptr, s, &dst);
    } else {
        Fill(s, x0, y0, kBigW, kBigH, kSurfaceHi);
        small_.Draw(s, g.coverUrl.empty() ? "Нет обложки" : "Загрузка обложки…", x0 + 24, y0 + kBigH / 2 - 12, cDim);
    }
    const int rx = x0 + kBigW + 48, rw = kScreenW - 60 - rx;
    title_.Draw(s, g.title, rx, y0, cText, rw);
    std::string meta = (g.releaseYear ? std::to_string(*g.releaseYear) : "год неизвестен") + " · " + (g.genre.empty() ? "жанр не указан" : g.genre) + " · PS4";
    small_.Draw(s, meta, rx, y0 + 58, cDim, rw);
    int y = y0 + 100;
    for (auto& line : body_.Wrap(g.description.empty() ? "Описание отсутствует." : g.description, rw, 3)) {
        body_.Draw(s, line, rx, y, cText);
        y += body_.LineHeight();
    }
    y += 16;
    if (g.editions.empty()) {
        body_.Draw(s, "Нет изданий с корректным CUSA ID", rx, y, cRed);
    } else {
        const int ei = std::min(detailsEdition_, (int)g.editions.size() - 1);
        const Edition& e = g.editions[(size_t)ei];
        std::string tab = "Издание " + std::to_string(ei + 1) + " из " + std::to_string(g.editions.size()) + ":  " + e.cusa + " · " + RuLabel(e.region);
        if (g.editions.size() > 1) tab = "◀  " + tab + "  ▶";
        Fill(s, rx, y, rw, 52, kSurfaceHi);
        h2_.Draw(s, tab, rx + 16, y + 8, cAccent, rw - 32);
        y += 70;
        std::string size = e.sizeBytes ? FormatBytes(*e.sizeBytes) : "неизвестен";
        small_.Draw(s, "Размер: " + size + "   ·   Content ID: " + (e.contentId.empty() ? "—" : e.contentId) + "   ·   Источник: " + e.source, rx, y, cDim, rw);
        y += 44;
        y = DrawStatusLine(s, rx, y, "Русская озвучка", StatusOf(e, "ru", LanguageAspect::Voice));
        y = DrawStatusLine(s, rx, y, "Русские субтитры", StatusOf(e, "ru", LanguageAspect::Subtitles));
        y = DrawStatusLine(s, rx, y, "Русский интерфейс", StatusOf(e, "ru", LanguageAspect::Interface));
        y = DrawStatusLine(s, rx, y, "Английская озвучка", StatusOf(e, "en", LanguageAspect::Voice));
        std::set<std::string> others;
        for (auto& v : Summarize(e))
            if (v.language != "ru" && v.language != "en" && v.status == VerificationStatus::Confirmed) others.insert(RuLanguageName(v.language));
        std::string list;
        for (auto& o : others) list += (list.empty() ? "" : ", ") + o;
        small_.Draw(s, "Другие языки", rx, y, cDim);
        small_.Draw(s, list.empty() ? "нет подтверждённых" : list, rx + 300, y, cText, rw - 300);
        y += 44;
        // Источники фактов
        std::set<std::string> srcs;
        for (auto& f : e.languages) srcs.insert(f.source + " (" + ToString(f.trust) + ")");
        std::string sl;
        for (auto& x : srcs) sl += (sl.empty() ? "" : ", ") + x;
        tiny_.Draw(s, "Источники сведений о языках: " + (sl.empty() ? std::string("нет") : sl), rx, y, cDim, rw);
        y += 40;
    }
    // Действия
    const int ay = std::max(y, y0 + kBigH + 24);
    const int ax = ay >= y0 + kBigH ? x0 : rx;
    const int aw = kScreenW - 60 - ax;
    const int visible = std::max(1, (kScreenH - 110 - ay) / 54);
    int first = std::max(0, detailsAction_ - visible + 1);
    for (int i = 0; i < visible && first + i < (int)detailsActions_.size(); i++) {
        int idx = first + i, yy = ay + i * 54;
        bool sel = idx == detailsAction_;
        Fill(s, ax, yy, aw, 46, sel ? kAccent : kSurfaceHi);
        small_.Draw(s, detailsActions_[(size_t)idx].label, ax + 16, yy + 10, sel ? cWhite : cText, aw - 32);
    }
    DrawHints(s, g.editions.size() > 1 ? "✕ выполнить   ↑↓ действия   ←→ издание (CUSA)   ○ назад" : "✕ выполнить   ↑↓ действия   ○ назад");
}

void App::DrawLibrary(SDL_Surface* s) {
    title_.Draw(s, "Моя библиотека", kContentX, 40, cText);
    std::string dirs;
    for (auto& d : p_->LibraryDirs()) dirs += (dirs.empty() ? "" : "   ·   ") + d.path;
    tiny_.Draw(s, "Папки: " + dirs, kContentX, 104, cDim, kContentW);
    if (library_.empty()) {
        body_.Draw(s, "PKG-файлы не найдены.", kContentX, 170, cDim);
        small_.Draw(s, "Скопируйте свои PKG на USB (корень или папку pkg) или в /data/pkg, затем нажмите □.", kContentX, 220, cDim, kContentW);
    }
    int& cur = listCursor_[kLibrary];
    int& scroll = listScroll_[kLibrary];
    const int rowH = 96, top = 150, visible = (kScreenH - 64 - top) / rowH;
    if (cur < scroll) scroll = cur;
    if (cur >= scroll + visible) scroll = cur - visible + 1;
    for (int i = 0; i < visible && scroll + i < (int)library_.size(); i++) {
        const LocalPkg& p = library_[(size_t)(scroll + i)];
        const int y = top + i * rowH;
        const bool sel = scroll + i == cur;
        Fill(s, kContentX, y, kContentW, rowH - 10, sel ? kSurfaceHi : kSurface);
        if (sel) Fill(s, kContentX, y, 6, rowH - 10, kAccent);
        const Game* g = p.info.valid ? catalog_.FindByCusa(p.info.titleId) : nullptr;
        body_.Draw(s, g ? g->title : p.fileName, kContentX + 24, y + 10, cText, kContentW - 48);
        std::string line;
        if (p.info.valid)
            line = p.info.titleId + " · " + RuLabel(p.info.kind) + " · " + FormatBytes(p.size) + " · " + p.location + " · " + p.fileName +
                   (g ? "" : " · нет в каталоге");
        else
            line = "Ошибка: " + p.info.error + " · " + p.location + " · " + p.fileName;
        small_.Draw(s, line, kContentX + 24, y + 50, p.info.valid ? cDim : cRed, kContentW - 48);
    }
    DrawHints(s, "✕ действия (установить, проверить, удалить)   □ обновить список   L1/R1 разделы");
}

void App::DrawDownloads(SDL_Surface* s) {
    title_.Draw(s, "Загрузки", kContentX, 40, cText);
    auto tasks = downloads_->Snapshot();
    tiny_.Draw(s, "Папка: " + p_->LibraryDirs().front().path + "   ·   ссылки берутся из вашего каталога (поле downloads у издания)", kContentX, 104, cDim, kContentW);
    if (tasks.empty()) {
        body_.Draw(s, "Загрузок нет.", kContentX, 170, cDim);
        small_.Draw(s, "Откройте игру в каталоге и выберите «Скачать». Ссылки на свои файлы добавляются в JSON каталога.", kContentX, 220, cDim, kContentW);
    }
    int& cur = listCursor_[kDownloads];
    if (cur >= (int)tasks.size()) cur = std::max(0, (int)tasks.size() - 1);
    int& scroll = listScroll_[kDownloads];
    const int rowH = 140, top = 150, visible = (kScreenH - 64 - top) / rowH;
    if (cur < scroll) scroll = cur;
    if (cur >= scroll + visible) scroll = cur - visible + 1;
    for (int i = 0; i < visible && scroll + i < (int)tasks.size(); i++) {
        const DownloadTask& t = tasks[(size_t)(scroll + i)];
        const int y = top + i * rowH;
        const bool sel = scroll + i == cur;
        Fill(s, kContentX, y, kContentW, rowH - 12, sel ? kSurfaceHi : kSurface);
        if (sel) Fill(s, kContentX, y, 6, rowH - 12, kAccent);
        body_.Draw(s, t.title + (t.cusa.empty() ? "" : "  ·  " + t.cusa), kContentX + 24, y + 10, cText, kContentW - 300);
        SDL_Color sc = t.state == DlState::Failed ? cRed : t.state == DlState::Done ? cGreen : t.state == DlState::Paused ? cYellow : cAccent;
        std::string st = RuLabel(t.state);
        body_.Draw(s, st, kContentX + kContentW - 24 - body_.Measure(st), y + 10, sc);
        const int bx = kContentX + 24, bw = kContentW - 48, by = y + 54;
        Fill(s, bx, by, bw, 14, kBorder);
        if (t.total > 0) Fill(s, bx, by, (int)(bw * std::min(1.0, (double)t.done / (double)t.total)), 14, t.state == DlState::Failed ? kRed : kAccent);
        std::string info = FormatBytes(t.done) + " из " + (t.total >= 0 ? FormatBytes(t.total) : "?");
        if (t.total > 0) info += " (" + std::to_string((int)(100.0 * (double)t.done / (double)t.total)) + "%)";
        if (t.state == DlState::Running && t.speed > 0) {
            info += "   ·   " + FormatBytes((int64_t)t.speed) + "/с";
            if (t.total > 0) info += "   ·   осталось " + FormatDuration((int64_t)((double)(t.total - t.done) / t.speed));
        }
        if (!t.sha256.empty()) info += "   ·   проверка SHA-256";
        small_.Draw(s, info, bx, y + 78, cDim, bw);
        if (!t.error.empty()) tiny_.Draw(s, t.error, bx, y + 106, cRed, bw);
        else if (!t.warning.empty()) tiny_.Draw(s, t.warning, bx, y + 106, cYellow, bw);
    }
    DrawHints(s, "✕ действия (пауза, продолжить, отменить, установить)   L1/R1 разделы");
}

void App::DrawSettings(SDL_Surface* s) {
    title_.Draw(s, "Настройки", kContentX, 40, cText);
    const char* items[] = {"Перечитать каталоги и библиотеку", insecureHttps_ ? "HTTPS без проверки сертификата: ВКЛ" : "HTTPS без проверки сертификата: выкл",
                           "Сохранить мои отметки о языках на USB"};
    int& cur = listCursor_[kSettings];
    for (int i = 0; i < 3; i++) {
        const int y = 120 + i * 66;
        Fill(s, kContentX, y, 900, 56, i == cur ? kAccent : kSurface);
        body_.Draw(s, items[i], kContentX + 20, y + 12, i == cur ? cWhite : cText, 860);
    }
    int y = 340;
    auto line = [&](const std::string& t, SDL_Color c) { small_.Draw(s, t, kContentX, y, c, kContentW); y += 34; };
    line("Nexus PS4 Manager 1.0 · " + p_->SystemInfo(), cText);
    line("Данные приложения: " + p_->DataDir(), cDim);
    std::string cd;
    for (auto& d : p_->CatalogDirs()) cd += (cd.empty() ? "" : "  ·  ") + d;
    line("Каталоги (*.json) ищутся в: " + cd, cDim);
    y += 8;
    h2_.Draw(s, "Загруженные каталоги", kContentX, y, cText);
    y += 48;
    if (catalogFiles_.empty()) line(demo_ ? "Своих каталогов нет — показан демо-каталог." : "Каталогов нет.", cYellow);
    for (size_t i = 0; i < catalogFiles_.size() && i < 4; i++) line(catalogFiles_[i], cDim);
    if (!catalogErrors_.empty()) {
        y += 8;
        h2_.Draw(s, "Замечания при загрузке: " + std::to_string(catalogErrors_.size()), kContentX, y, cYellow);
        y += 48;
        for (size_t i = 0; i < catalogErrors_.size() && i < 5; i++) line(catalogErrors_[i], cDim);
    }
    DrawHints(s, "✕ выполнить   ↑↓ выбор   L1/R1 разделы");
}

void App::DrawMenu(SDL_Surface* s) {
    const Menu& m = menus_.back();
    Fill(s, 0, 0, kScreenW, kScreenH, kShade);
    const int w = 1000;
    std::vector<std::string> titleLines;
    size_t start = 0;
    while (true) {
        size_t nl = m.title.find('\n', start);
        std::string part = m.title.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        for (auto& l : small_.Wrap(part, w - 80, 4)) titleLines.push_back(l);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    const int h = 60 + (int)titleLines.size() * 36 + 24 + (int)m.items.size() * 64 + 30;
    const int x = (kScreenW - w) / 2, y = std::max(40, (kScreenH - h) / 2);
    Fill(s, x, y, w, h, kSurface);
    Frame(s, x, y, w, h, kBorder, 2);
    int yy = y + 40;
    for (size_t i = 0; i < titleLines.size(); i++) {
        (i == 0 ? body_ : small_).Draw(s, titleLines[i], x + 40, yy, i == 0 ? cText : cDim, w - 80);
        yy += i == 0 ? 44 : 34;
    }
    yy += 16;
    for (int i = 0; i < (int)m.items.size(); i++) {
        const bool sel = i == m.cursor;
        const MenuItem& it = m.items[(size_t)i];
        Fill(s, x + 40, yy, w - 80, 54, sel ? kAccent : kSurfaceHi);
        body_.Draw(s, it.label, x + 60, yy + 12, !it.enabled ? cDim : sel ? cWhite : cText, w - 120);
        yy += 64;
    }
    DrawHints(s, "✕ выбрать   ↑↓ выбор   ○ закрыть");
}

void App::DrawKeyboard(SDL_Surface* s) {
    Fill(s, 0, 0, kScreenW, kScreenH, kShade);
    const int w = 1240, h = 640, x = (kScreenW - w) / 2, y = 200;
    Fill(s, x, y, w, h, kSurface);
    h2_.Draw(s, "Поиск", x + 40, y + 30, cText);
    Fill(s, x + 40, y + 90, w - 80, 64, kBg);
    std::string txt = EncodeUtf8(kb_.text);
    body_.Draw(s, txt + "_", x + 60, y + 106, cText, w - 120);
    const char** rows = kb_.layout == 0 ? kKbRu : kKbEn;
    const int key = 80, gap = 10;
    for (int r = 0; r < 4; r++) {
        auto cps = DecodeUtf8(rows[r]);
        int rowW = (int)cps.size() * (key + gap) - gap, kx = x + (w - rowW) / 2, ky = y + 190 + r * (key + gap) - 20;
        for (int c = 0; c < (int)cps.size(); c++) {
            bool sel = kb_.row == r && kb_.col == c;
            Fill(s, kx + c * (key + gap), ky, key, key - 20, sel ? kAccent : kSurfaceHi);
            std::string ch = EncodeUtf8({cps[(size_t)c]});
            body_.Draw(s, ch, kx + c * (key + gap) + (key - body_.Measure(ch)) / 2, ky + 14, sel ? cWhite : cText);
        }
    }
    const int sw = 260, sy = y + 190 + 4 * (key + gap) - 10, sx = x + (w - (4 * sw + 3 * gap)) / 2;
    for (int c = 0; c < 4; c++) {
        bool sel = kb_.row == 4 && kb_.col == c;
        Fill(s, sx + c * (sw + gap), sy, sw, 60, sel ? kAccent : kSurfaceHi);
        small_.Draw(s, kKbSpecial[c], sx + c * (sw + gap) + (sw - small_.Measure(kKbSpecial[c])) / 2, sy + 16, sel ? cWhite : cText);
    }
    DrawHints(s, "✕ ввод   □ стереть   △ пробел   L1/R1 RU/EN   OPTIONS готово   ○ отмена");
}

void App::DrawJob(SDL_Surface* s) {
    Fill(s, 0, 0, kScreenW, kScreenH, kShade);
    const int w = 900, x = (kScreenW - w) / 2, y = 440;
    Fill(s, x, y, w, 200, kSurface);
    body_.Draw(s, job_->title, x + 40, y + 36, cText, w - 80);
    Fill(s, x + 40, y + 110, w - 80, 20, kBorder);
    Fill(s, x + 40, y + 110, (int)((w - 80) * job_->progress.load()), 20, kAccent);
    small_.Draw(s, std::to_string((int)(job_->progress.load() * 100)) + "%", x + 40, y + 146, cDim);
}

void App::DrawToast(SDL_Surface* s) {
    if (toast_.empty() || now_ > toastUntil_) return;
    const int w = std::min(1300, small_.Measure(toast_) + 60), x = kSideW + (kScreenW - kSideW - w) / 2, y = kScreenH - 150;
    Fill(s, x, y, w, 60, toastError_ ? kRed : kGreen);
    small_.Draw(s, toast_, x + 30, y + 16, cWhite, w - 60);
}

}  // namespace nexus
