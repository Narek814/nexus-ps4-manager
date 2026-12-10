// Тесты ядра (запускаются на Linux: make -C ps4 test). Без сторонних библиотек.
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../core/catalog.h"
#include "../core/json.h"
#include "../core/localization.h"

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

static LanguageFact F(bool present, SourceTrust t, const char* src = "s", const char* at = "2026-01-01") {
    LanguageFact f;
    f.language = "ru"; f.aspect = LanguageAspect::Voice; f.present = present; f.trust = t; f.source = src; f.observedAt = at;
    return f;
}

// ---------- CUSA ----------
TEST(cusa_normalize) {
    CHECK_EQ(NormalizeCusa("CUSA00419"), "CUSA00419");
    CHECK_EQ(NormalizeCusa(" cusa-00419 "), "CUSA00419");
    CHECK(!IsValidCusa(""));
    CHECK(!IsValidCusa("CUSA0041"));
    CHECK(!IsValidCusa("CUSA004190"));
    CHECK(!IsValidCusa("PPSA01234"));
    CHECK(!IsValidCusa("CUSAABCDE"));
}

// ---------- Локализация (те же случаи, что в C#-тестах) ----------
TEST(resolve_rules) {
    CHECK_EQ(Resolve({}), VerificationStatus::Unconfirmed);
    CHECK_EQ(Resolve({F(true, SourceTrust::Hint, "sfo"), F(true, SourceTrust::Hint, "region")}), VerificationStatus::Unconfirmed);
    CHECK_EQ(Resolve({F(false, SourceTrust::Hint, "a"), F(false, SourceTrust::Hint, "b")}), VerificationStatus::Unconfirmed);
    CHECK_EQ(Resolve({F(true, SourceTrust::Community)}), VerificationStatus::Unconfirmed);
    CHECK_EQ(Resolve({F(true, SourceTrust::Community, "a"), F(true, SourceTrust::Community, "b")}), VerificationStatus::Confirmed);
    CHECK_EQ(Resolve({F(false, SourceTrust::Community, "a"), F(false, SourceTrust::Community, "b")}), VerificationStatus::Absent);
    CHECK_EQ(Resolve({F(true, SourceTrust::Community, "a"), F(true, SourceTrust::Community, "b"), F(false, SourceTrust::Community, "c")}), VerificationStatus::Unconfirmed);
    CHECK_EQ(Resolve({F(true, SourceTrust::Community, "a"), F(true, SourceTrust::Community, "b"), F(false, SourceTrust::Official, "store")}), VerificationStatus::Absent);
    CHECK_EQ(Resolve({F(true, SourceTrust::Official, "a"), F(false, SourceTrust::Official, "b")}), VerificationStatus::Unconfirmed);
    CHECK_EQ(Resolve({F(false, SourceTrust::Official, "store"), F(false, SourceTrust::UserVerified, "me", "2026-01-02"), F(true, SourceTrust::UserVerified, "me2", "2026-01-03")}), VerificationStatus::Confirmed);
    // Один и тот же источник дважды — это не два источника.
    CHECK_EQ(Resolve({F(true, SourceTrust::Community, "a"), F(true, SourceTrust::Community, "a")}), VerificationStatus::Unconfirmed);
}

// ---------- JSON ----------
TEST(json_roundtrip_and_unicode) {
    auto r = json::Parse(R"({"a":[1,2.5,-3e2,true,false,null],"s":"Привет \u0021 \ud83d\ude00 \"x\"\n","o":{}})");
    CHECK(r.ok);
    CHECK_EQ(r.value["a"].Items().size(), 6u);
    CHECK_EQ(r.value["a"].Items()[2].AsNumber(), -300);
    CHECK_EQ(r.value["s"].AsString(), "Привет ! \xF0\x9F\x98\x80 \"x\"\n");
    auto again = json::Parse(json::Serialize(r.value));
    CHECK(again.ok);
    CHECK_EQ(again.value["s"].AsString(), r.value["s"].AsString());
    CHECK(again.value["o"].IsObject());
}

TEST(json_rejects_invalid) {
    for (const char* bad : {"", "{", "[1,]", "{\"a\" 1}", "01", "\"abc", "\"\\x\"", "tru", "{} x", "\"\\ud800\"", "1.", "-"}) {
        auto r = json::Parse(bad);
        CHECK(!r.ok);
        if (r.ok) printf("    accepted: %s\n", bad);
    }
    std::string deep(200, '[');
    CHECK(!json::Parse(deep).ok);  // защита от переполнения стека
}

// ---------- Каталог ----------
static const char* kDoc = R"({
  "formatVersion": 1, "source": "test",
  "games": [
    {"title": "The Last of Us Remastered", "genre": "Экшен", "releaseYear": 2014,
     "editions": [
       {"cusa": "CUSA00552", "region": "europe", "sizeBytes": 48000000000,
        "languages": [
          {"language": "ru", "aspect": "voice", "present": true, "trust": "official"},
          {"language": "ru", "aspect": "subtitles", "present": true, "trust": "official"},
          {"language": "EN", "aspect": "voice", "present": true, "trust": "official"}]},
       {"cusa": "CUSA00556", "region": "america",
        "languages": [{"language": "ru", "aspect": "voice", "present": false, "trust": "official"},
                      {"language": "ru", "aspect": "subtitles", "present": true, "trust": "official"}]}]},
    {"title": "Ёлочный Экспресс", "genre": "Гонки", "releaseYear": 2020,
     "editions": [{"cusa": "cusa-12345", "region": "russia",
        "languages": [{"language": "ru", "aspect": "voice", "present": true, "trust": "hint"}]}]},
    {"title": "Alpha Strike", "genre": "Стратегия",
     "editions": [{"cusa": "CUSA99999", "languages": [{"language": "ru", "aspect": "subtitles", "present": true, "trust": "community", "source": "a"},
                                                       {"language": "ru", "aspect": "subtitles", "present": true, "trust": "community", "source": "b"}]}]},
    {"title": "", "editions": []},
    {"title": "Broken", "editions": [{"cusa": "XXXX1"}]}
  ]})";

static Catalog Loaded() {
    Catalog c;
    auto r = c.LoadJson(kDoc, "fallback");
    CHECK(r.ok);
    return c;
}

static Query Q(const char* text) { Query q; q.text = text; return q; }

static std::vector<std::string> Titles(const std::vector<const Game*>& v) {
    std::vector<std::string> t;
    for (auto* g : v) t.push_back(g->title);
    return t;
}

TEST(load_report_and_errors) {
    Catalog c;
    auto r = c.LoadJson(kDoc, "fallback");
    CHECK(r.ok);
    CHECK_EQ(r.games, 4);       // пустое название пропущено
    CHECK_EQ(c.Size(), 4u);
    CHECK_EQ(r.errors.size(), 2u);  // пустое название + плохой CUSA
    CHECK(c.FindByCusa("CUSA12345") != nullptr);
    CHECK(!c.LoadJson("{\"formatVersion\": 2}", "x").ok);
    CHECK(!c.LoadJson("not json", "x").ok);
}

TEST(search_title_cyrillic_and_cusa) {
    auto c = Loaded();
    CHECK_EQ(Titles(c.Search(Q("last rem"))), std::vector<std::string>{"The Last of Us Remastered"});
    CHECK_EQ(Titles(c.Search(Q("елочный"))).size(), 1u);    // ё == е, регистр не важен
    CHECK_EQ(Titles(c.Search(Q("ЭКСП"))).size(), 1u);
    CHECK(c.Search(Q("zzz")).empty());
    CHECK(c.Search(Q("ast")).empty());                     // только с начала слова
    CHECK_EQ(Titles(c.Search(Q("cusa-00556"))), std::vector<std::string>{"The Last of Us Remastered"});
    CHECK_EQ(c.Search(Q("CUSA0")).size(), 1u);
    CHECK_EQ(c.Search(Q("cusa")).size(), 3u);  // у «Broken» нет корректных изданий
    CHECK_EQ(c.Search(Q("   ")).size(), 4u);
}

TEST(sort_and_filters) {
    auto c = Loaded();
    Query q;
    CHECK_EQ(Titles(c.Search(q)), (std::vector<std::string>{"Alpha Strike", "Broken", "The Last of Us Remastered", "Ёлочный Экспресс"}));
    q.sort = SortOrder::YearDesc;
    CHECK_EQ(Titles(c.Search(q)).front(), "Ёлочный Экспресс");
    CHECK_EQ(Titles(c.Search(q))[1], "The Last of Us Remastered");
    q = {}; q.genre = "гонки";
    CHECK_EQ(c.Search(q).size(), 1u);
    q = {}; q.region = Region::America;
    CHECK_EQ(c.Search(q).size(), 1u);
    CHECK_EQ(c.Genres().size(), 3u);
}

TEST(ru_filters_only_confirmed_and_same_edition) {
    auto c = Loaded();
    Query q; q.ruVoiceOnly = true;
    // «Ёлочный» имеет только hint — не попадает. TLOU — EU-издание подтверждено.
    CHECK_EQ(Titles(c.Search(q)), std::vector<std::string>{"The Last of Us Remastered"});
    q = {}; q.ruSubtitlesOnly = true;
    CHECK_EQ(Titles(c.Search(q)), (std::vector<std::string>{"Alpha Strike", "The Last of Us Remastered"}));

    // Озвучка и субтитры должны быть у ОДНОГО издания.
    Catalog mix;
    CHECK(mix.LoadJson(R"({"games":[{"title":"Mix","editions":[
        {"cusa":"CUSA00001","languages":[{"language":"ru","aspect":"voice","present":true,"trust":"official"}]},
        {"cusa":"CUSA00002","languages":[{"language":"ru","aspect":"subtitles","present":true,"trust":"official"}]}]}]})", "t").ok);
    q = {}; q.ruVoiceOnly = true; q.ruSubtitlesOnly = true;
    CHECK(mix.Search(q).empty());
}

TEST(language_is_per_edition) {
    auto c = Loaded();
    auto* g = c.FindByCusa("CUSA00552");
    CHECK(g != nullptr);
    CHECK_EQ(StatusOf(g->editions[0], "ru", LanguageAspect::Voice), VerificationStatus::Confirmed);
    CHECK_EQ(StatusOf(g->editions[1], "ru", LanguageAspect::Voice), VerificationStatus::Absent);
    CHECK_EQ(BestStatus(*g, "ru", LanguageAspect::Voice), VerificationStatus::Confirmed);
    CHECK_EQ(StatusOf(g->editions[0], "en", LanguageAspect::Voice), VerificationStatus::Confirmed);  // "EN" нормализован
    auto v = Summarize(g->editions[0]);
    CHECK_EQ(v.size(), 3u);
}

TEST(merge_second_file_and_user_verified) {
    auto c = Loaded();
    // Второй файл: то же издание по CUSA — игра не дублируется, факты добавляются.
    auto r = c.LoadJson(R"({"source":"other","games":[{"title":"Ёлочный Экспресс","editions":[{"cusa":"CUSA12345",
        "languages":[{"language":"ru","aspect":"voice","present":true,"trust":"official"}]}]}]})", "x");
    CHECK(r.ok);
    CHECK_EQ(c.Size(), 4u);
    CHECK_EQ(StatusOf(c.FindByCusa("CUSA12345")->editions[0], "ru", LanguageAspect::Voice), VerificationStatus::Confirmed);
    // Пользователь проверил на консоли: озвучки нет — это главнее официального источника.
    CHECK(c.SetUserVerified("cusa12345", "RU", LanguageAspect::Voice, false, "2026-12-10T00:00:00Z"));
    CHECK_EQ(StatusOf(c.FindByCusa("CUSA12345")->editions[0], "ru", LanguageAspect::Voice), VerificationStatus::Absent);
    CHECK(!c.SetUserVerified("CUSA77777", "ru", LanguageAspect::Voice, true, "x"));
}

TEST(export_roundtrip) {
    auto c = Loaded();
    c.SetUserVerified("CUSA00552", "ru", LanguageAspect::Interface, true, "2026-12-10");
    std::string text = json::Serialize(c.ToJson());
    Catalog d;
    auto r = d.LoadJson(text, "x");
    CHECK(r.ok);
    CHECK_EQ(d.Size(), c.Size());
    auto* g = d.FindByCusa("CUSA00552");
    CHECK(g && g->editions[0].sizeBytes && *g->editions[0].sizeBytes == 48000000000LL);
    CHECK_EQ(StatusOf(g->editions[0], "ru", LanguageAspect::Interface), VerificationStatus::Confirmed);
    CHECK_EQ(g->editions[0].region, Region::Europe);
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
