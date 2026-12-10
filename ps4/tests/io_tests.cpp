// Тесты SHA-256, заголовка PKG, менеджера загрузок (поддельный сервер) и библиотеки.
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "../core/catalog.h"
#include "../core/downloads.h"
#include "../core/library.h"
#include "../core/pkg.h"
#include "../core/sha256.h"

using namespace nexus;

static int g_failed = 0, g_checks = 0;
static std::vector<std::pair<const char*, std::function<void()>>>& Registry() {
    static std::vector<std::pair<const char*, std::function<void()>>> r;
    return r;
}
struct Reg { Reg(const char* n, std::function<void()> f) { Registry().emplace_back(n, std::move(f)); } };
#define TEST(name) static void name(); static Reg reg_##name(#name, name); static void name()
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_failed++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) CHECK((a) == (b))

static std::string TmpDir() {
    char tmpl[] = "/tmp/nexus-test-XXXXXX";
    return mkdtemp(tmpl);
}
static void WriteFile(const std::string& p, const std::string& d) { FILE* f = fopen(p.c_str(), "wb"); fwrite(d.data(), 1, d.size(), f); fclose(f); }
static std::string ReadFile(const std::string& p) { std::string s; FILE* f = fopen(p.c_str(), "rb"); if (!f) return s; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); return s; }
static bool Exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

static std::string FakePkg(const char* contentId, uint32_t type, size_t bodySize) {
    std::string d(0x1000 + bodySize, '\0');
    d[0] = 0x7F; d[1] = 'C'; d[2] = 'N'; d[3] = 'T';
    memcpy(&d[0x40], contentId, strlen(contentId));
    d[0x74] = (char)(type >> 24); d[0x75] = (char)(type >> 16); d[0x76] = (char)(type >> 8); d[0x77] = (char)type;
    uint64_t size = d.size();
    for (int i = 0; i < 8; i++) d[0x430 + i] = (char)(size >> (56 - 8 * i));
    for (size_t i = 0x1000; i < d.size(); i++) d[i] = (char)(i * 31);
    return d;
}

// ---------- SHA-256 ----------
TEST(sha256_vectors) {
    CHECK_EQ(Sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK_EQ(Sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK_EQ(Sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK_EQ(Sha256Hex(std::string(1000000, 'a')), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // Побайтовая подача даёт тот же результат.
    Sha256 s;
    std::string m = "The quick brown fox jumps over the lazy dog";
    for (char c : m) s.Update(&c, 1);
    CHECK_EQ(s.HexDigest(), "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
    auto dir = TmpDir();
    WriteFile(dir + "/f", m);
    CHECK_EQ(Sha256File(dir + "/f"), "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592");
    CHECK_EQ(Sha256File(dir + "/missing"), "");
}

// ---------- PKG ----------
TEST(pkg_header) {
    auto d = FakePkg("EP0000-CUSA00552_00-TLOUREMASTERED00", 0x1A, 16);
    auto i = ParsePkgHeader((const uint8_t*)d.data(), d.size());
    CHECK(i.valid);
    CHECK_EQ(i.titleId, "CUSA00552");
    CHECK_EQ(i.contentId, "EP0000-CUSA00552_00-TLOUREMASTERED00");
    CHECK_EQ(i.kind, PkgKind::Game);
    CHECK_EQ(i.declaredSize, (uint64_t)d.size());
    CHECK_EQ(std::string(BgftPackageType(PkgKind::Patch)), "PS4DP");
    auto p = FakePkg("UP0000-CUSA00001_00-PATCH00000000000", 0x1E, 0);
    CHECK_EQ(ParsePkgHeader((const uint8_t*)p.data(), p.size()).kind, PkgKind::Patch);
    std::string bad(0x500, 'x');
    CHECK(!ParsePkgHeader((const uint8_t*)bad.data(), bad.size()).valid);
    CHECK(!ParsePkgHeader((const uint8_t*)d.data(), 0x100).valid);
    auto junk = d; junk[0x45] = 1;  // управляющий символ в Content ID
    CHECK(!ParsePkgHeader((const uint8_t*)junk.data(), junk.size()).valid);
}

// ---------- Поддельный HTTP-сервер ----------
struct FakeServer : HttpTransport {
    std::string body;
    bool supportsRange = true;
    int status = 200;
    size_t failAfter = 0;      // оборвать соединение после N байт (0 — не обрывать)
    size_t chunk = 1000;
    int calls = 0;
    std::vector<int64_t> ranges;
    std::function<void(size_t)> onChunk;

    std::string Get(const std::string&, int64_t from, const std::function<bool(int, int64_t)>& onStart,
                    const std::function<bool(const uint8_t*, size_t)>& onData) override {
        calls++;
        ranges.push_back(from);
        if (status != 200) { onStart(status, -1); return ""; }
        size_t start = (supportsRange && from > 0) ? (size_t)from : 0;
        if (!onStart(supportsRange && from > 0 ? 206 : 200, (int64_t)(body.size() - start))) return "";
        size_t sent = 0;
        for (size_t pos = start; pos < body.size(); pos += chunk) {
            size_t n = std::min(chunk, body.size() - pos);
            if (failAfter && sent + n > failAfter) { failAfter = 0; return "Соединение разорвано"; }
            if (!onData((const uint8_t*)body.data() + pos, n)) return "";
            sent += n;
            if (onChunk) onChunk(pos + n);
        }
        return "";
    }
};

TEST(download_complete_with_hash) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = FakePkg("IV0000-NXPS00002_00-TESTTESTTESTTEST", 0x1A, 50000);
    DownloadManager m(&srv, dir + "/dl", dir + "/state.json");
    int id = m.Add("https://example.org/files/my%20game.pkg?token=1", "My Game", "CUSA00001", Sha256Hex(srv.body));
    CHECK(m.RunOnce());
    auto t = m.Snapshot()[0];
    CHECK_EQ(t.id, id);
    CHECK_EQ(t.state, DlState::Done);
    CHECK_EQ(t.done, (int64_t)srv.body.size());
    CHECK(t.warning.empty());
    CHECK_EQ(t.dest, dir + "/dl/my20game.pkg");
    CHECK_EQ(ReadFile(t.dest), srv.body);
    CHECK(!Exists(t.dest + ".part"));
    CHECK(!m.RunOnce());
}

TEST(download_resume_after_network_error) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = std::string(30000, 'z');
    srv.failAfter = 12000;
    DownloadManager m(&srv, dir, "");
    int id = m.Add("http://x/a.pkg", "A", "", Sha256Hex(srv.body));
    m.RunOnce();
    auto t = m.Snapshot()[0];
    CHECK_EQ(t.state, DlState::Failed);
    CHECK_EQ(t.error, "Соединение разорвано");
    CHECK_EQ(t.done, 12000);
    m.Resume(id);
    m.RunOnce();
    t = m.Snapshot()[0];
    CHECK_EQ(t.state, DlState::Done);
    CHECK_EQ(srv.ranges.back(), 12000);  // продолжили с места обрыва
    CHECK_EQ(ReadFile(t.dest), srv.body);
    CHECK_EQ(t.warning, "Файл загружен, но это не PS4 PKG");
}

TEST(download_server_without_range_restarts) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = std::string(20000, 'q');
    srv.failAfter = 5000;
    srv.supportsRange = false;
    DownloadManager m(&srv, dir, "");
    int id = m.Add("http://x/b.pkg", "B", "", "");
    m.RunOnce();
    m.Resume(id);
    m.RunOnce();
    auto t = m.Snapshot()[0];
    CHECK_EQ(t.state, DlState::Done);
    CHECK_EQ(ReadFile(t.dest), srv.body);  // не задвоили начало
}

TEST(download_pause_resume_cancel) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = std::string(10000, 'p');
    DownloadManager m(&srv, dir, dir + "/state.json");
    int id = m.Add("http://x/c.pkg", "C", "", "");
    srv.onChunk = [&](size_t pos) { if (pos == 3000) m.Pause(id); };
    m.RunOnce();
    auto t = m.Snapshot()[0];
    CHECK_EQ(t.state, DlState::Paused);
    CHECK_EQ(t.done, 3000);
    CHECK(Exists(t.dest + ".part"));

    // Перезапуск приложения: состояние восстанавливается из файла.
    {
        DownloadManager m2(&srv, dir, dir + "/state.json");
        auto s = m2.Snapshot();
        CHECK_EQ(s.size(), 1u);
        CHECK_EQ(s[0].state, DlState::Paused);
        CHECK_EQ(s[0].done, 3000);
    }

    srv.onChunk = [&](size_t pos) { if (pos == 6000) m.Cancel(id); };
    m.Resume(id);
    m.RunOnce();
    t = m.Snapshot()[0];
    CHECK_EQ(t.state, DlState::Canceled);
    CHECK(!Exists(t.dest + ".part"));
    m.Remove(id);
    CHECK(m.Snapshot().empty());
}

TEST(download_bad_hash_http_error_and_space) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = "hello";
    DownloadManager m(&srv, dir, "");
    int id = m.Add("http://x/d.pkg", "D", "", std::string(64, '0'));
    m.RunOnce();
    auto t = m.Snapshot()[0];
    CHECK_EQ(t.state, DlState::Failed);
    CHECK_EQ(t.error, "SHA-256 не совпадает — файл повреждён");
    CHECK(t.restartFromZero);
    srv.body = "hello again";
    m.Resume(id);
    m.RunOnce();
    CHECK_EQ(srv.ranges.back(), 0);  // испорченный файл перекачивается с нуля

    FakeServer e404;
    e404.status = 404;
    DownloadManager m3(&e404, dir, "");
    m3.Add("http://x/e.pkg", "E", "", "");
    m3.RunOnce();
    CHECK_EQ(m3.Snapshot()[0].error, "Сервер ответил HTTP 404");

    FakeServer big;
    big.body = std::string(5000, 'b');
    DownloadManager m4(&big, dir, "");
    m4.freeSpace = [](const std::string&) -> int64_t { return 100; };
    m4.Add("http://x/f.pkg", "F", "", "");
    m4.RunOnce();
    CHECK(m4.Snapshot()[0].error.find("Недостаточно места") == 0);
}

TEST(download_dest_names_do_not_collide) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = "x";
    DownloadManager m(&srv, dir, "");
    m.Add("http://x/same.pkg", "1", "", "");
    m.Add("http://y/same.pkg", "2", "", "");
    m.Add("http://z/", "3", "CUSA00009", "");
    m.Add("http://z/../../etc/passwd", "4", "", "");
    auto s = m.Snapshot();
    CHECK_EQ(s[0].dest, dir + "/same.pkg");
    CHECK_EQ(s[1].dest, dir + "/same_2.pkg");
    CHECK_EQ(s[2].dest, dir + "/CUSA00009.pkg");
    CHECK_EQ(s[3].dest, dir + "/passwd.pkg");
}

TEST(download_worker_thread) {
    auto dir = TmpDir();
    FakeServer srv;
    srv.body = std::string(4000, 'w');
    DownloadManager m(&srv, dir, "");
    m.StartWorker();
    m.Add("http://x/w.pkg", "W", "", "");
    for (int i = 0; i < 200 && m.Snapshot()[0].state != DlState::Done; i++) usleep(10000);
    CHECK_EQ(m.Snapshot()[0].state, DlState::Done);
    m.StopWorker();
}

TEST(format_helpers) {
    CHECK_EQ(FormatBytes(512), "512 Б");
    CHECK_EQ(FormatBytes(1536LL << 20), "1.50 ГБ");
    CHECK_EQ(FormatDuration(3725), "1 ч 02 мин");
    CHECK_EQ(FormatDuration(-1), "—");
}

// ---------- Библиотека ----------
TEST(library_scan_and_delete) {
    auto dir = TmpDir();
    mkdir((dir + "/data").c_str(), 0777);
    mkdir((dir + "/usb").c_str(), 0777);
    mkdir((dir + "/usb/games").c_str(), 0777);
    mkdir((dir + "/usb/games/deep").c_str(), 0777);
    WriteFile(dir + "/data/a.pkg", FakePkg("EP0000-CUSA00001_00-AAAAAAAAAAAAAAAA", 0x1A, 0));
    WriteFile(dir + "/usb/games/B.PKG", FakePkg("EP0000-CUSA00002_00-BBBBBBBBBBBBBBBB", 0x1E, 0));
    WriteFile(dir + "/usb/games/deep/c.pkg", "x");
    WriteFile(dir + "/usb/readme.txt", "x");
    WriteFile(dir + "/usb/broken.pkg", "not a pkg");
    std::vector<LibraryDir> dirs = {{dir + "/data", "Внутренняя память", true}, {dir + "/usb", "USB 1", false}};
    auto list = ScanLibrary(dirs, 1);
    CHECK_EQ(list.size(), 3u);  // deep/ глубже лимита
    CHECK_EQ(list[0].fileName, "a.pkg");   // без учёта регистра
    CHECK(list[0].deletable);
    CHECK_EQ(list[1].fileName, "B.PKG");
    CHECK_EQ(list[1].info.titleId, "CUSA00002");
    CHECK_EQ(list[1].location, "USB 1");
    CHECK(!list[1].deletable);
    CHECK(!list[2].info.valid);  // broken.pkg
    CHECK_EQ(DeleteLocalPkg(dirs, dir + "/usb/broken.pkg"), "Удалять можно только файлы из папки загрузок приложения");
    CHECK_EQ(DeleteLocalPkg(dirs, dir + "/data/../usb/broken.pkg"), "Недопустимый путь");
    CHECK_EQ(DeleteLocalPkg(dirs, dir + "/data/a.pkg"), "");
    CHECK(!Exists(dir + "/data/a.pkg"));
}

// ---------- Каталог: ссылки и отметки пользователя ----------
TEST(catalog_downloads_and_user_marks_export) {
    Catalog c;
    auto r = c.LoadJson(R"({"games":[{"title":"G","editions":[{"cusa":"CUSA00001","downloads":[
        {"url":"https://my.nas/g.pkg","label":"Мой бэкап","sha256":"ABCDEF0000000000000000000000000000000000000000000000000000000000","sizeBytes":123},
        {"url":"ftp://bad"}, {"url":"https://my.nas/g.pkg"}]}]}]})", "t");
    CHECK(r.ok);
    CHECK_EQ(r.errors.size(), 1u);
    auto& e = c.FindByCusa("CUSA00001")->editions[0];
    CHECK_EQ(e.downloads.size(), 1u);
    CHECK_EQ(e.downloads[0].sha256.substr(0, 6), "abcdef");
    c.SetUserVerified("CUSA00001", "ru", LanguageAspect::Voice, true, "2026-12-10");
    auto marks = json::Serialize(c.ToJson(true));
    CHECK(marks.find("my.nas") == std::string::npos);  // в отметках нет ссылок
    Catalog d;
    d.LoadJson(R"({"games":[{"title":"G","editions":[{"cusa":"CUSA00001"}]}]})", "base");
    d.LoadJson(marks, "user");
    CHECK_EQ(d.FindByCusa("CUSA00001")->editions[0].languages.size(), 1u);
    auto full = json::Serialize(c.ToJson());
    Catalog f;
    f.LoadJson(full, "x");
    CHECK_EQ(f.FindByCusa("CUSA00001")->editions[0].downloads.size(), 1u);
}

int main() {
    for (auto& t : Registry()) {
        int before = g_failed;
        t.second();
        printf("%s %s\n", g_failed == before ? "ok  " : "FAIL", t.first);
    }
    printf("\n%zu tests, %d checks, %d failed\n", Registry().size(), g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
