#include "catalog.h"

#include <algorithm>
#include <cctype>
#include <set>

#include "localization.h"

namespace nexus {

std::string FoldForSearch(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { o += (char)tolower(c); continue; }
        if (i + 1 < s.size()) {
            unsigned char d = (unsigned char)s[i + 1];
            uint32_t cp = 0;
            if ((c & 0xE0) == 0xC0 && (d & 0xC0) == 0x80) cp = ((c & 0x1F) << 6) | (d & 0x3F);
            if (cp >= 0x0410 && cp <= 0x042F) cp += 0x20;          // А-Я → а-я
            if (cp == 0x0401 || cp == 0x0451) cp = 0x0435;          // Ё/ё → е
            if (cp >= 0x0400 && cp <= 0x04FF) {
                o += (char)(0xC0 | (cp >> 6));
                o += (char)(0x80 | (cp & 0x3F));
                i++;
                continue;
            }
        }
        o += (char)c;
    }
    return o;
}

static std::vector<std::string> Words(const std::string& folded) {
    std::vector<std::string> w;
    std::string cur;
    for (char c : folded) {
        unsigned char u = (unsigned char)c;
        bool sep = u < 0x80 && !isalnum(u);
        if (sep) { if (!cur.empty()) w.push_back(cur), cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) w.push_back(cur);
    return w;
}

// Каждое слово запроса должно быть началом какого-то слова названия.
static bool TitleMatches(const std::string& title, const std::vector<std::string>& queryWords) {
    auto tw = Words(FoldForSearch(title));
    for (auto& q : queryWords) {
        bool hit = false;
        for (auto& t : tw)
            if (t.compare(0, q.size(), q) == 0) { hit = true; break; }
        if (!hit) return false;
    }
    return true;
}

static bool Iequal(const std::string& a, const std::string& b) { return FoldForSearch(a) == FoldForSearch(b); }

Edition* Catalog::FindEdition(const std::string& cusa, size_t* gameIndex) {
    for (size_t gi = 0; gi < games_.size(); gi++)
        for (auto& e : games_[gi].editions)
            if (e.cusa == cusa) { if (gameIndex) *gameIndex = gi; return &e; }
    return nullptr;
}

const Game* Catalog::FindByCusa(const std::string& cusa) const {
    auto n = NormalizeCusa(cusa);
    for (auto& g : games_)
        for (auto& e : g.editions)
            if (e.cusa == n) return &g;
    return nullptr;
}

static void UpsertFact(Edition& e, const LanguageFact& f) {
    for (auto& x : e.languages)
        if (x.language == f.language && x.aspect == f.aspect && x.source == f.source) { x = f; return; }
    e.languages.push_back(f);
}

LoadReport Catalog::LoadJson(const std::string& text, const std::string& fallbackSource) {
    LoadReport r;
    auto parsed = json::Parse(text);
    if (!parsed.ok) { r.fatal = "Ошибка JSON " + parsed.error; return r; }
    const auto& doc = parsed.value;
    if (!doc.IsObject()) { r.fatal = "Корень файла должен быть объектом"; return r; }
    int ver = (int)doc["formatVersion"].AsNumber(1);
    if (ver != 1) { r.fatal = "Неподдерживаемая версия формата: " + std::to_string(ver); return r; }
    std::string docSource = doc["source"].AsString().empty() ? fallbackSource : doc["source"].AsString();

    for (auto& jg : doc["games"].Items()) {
        const std::string title = jg["title"].AsString();
        if (title.empty()) { r.errors.push_back("Игра без названия пропущена"); continue; }

        // Ищем существующую игру по любому CUSA её изданий.
        size_t gi = games_.size();
        for (auto& je : jg["editions"].Items()) {
            size_t found;
            if (FindEdition(NormalizeCusa(je["cusa"].AsString()), &found)) { gi = found; break; }
        }
        if (gi == games_.size()) games_.push_back(Game{});
        Game& g = games_[gi];
        g.title = title;
        if (!jg["description"].AsString().empty()) g.description = jg["description"].AsString();
        if (!jg["genre"].AsString().empty()) g.genre = jg["genre"].AsString();
        if (jg["releaseYear"].type() == json::Value::Type::Number) g.releaseYear = (int)jg["releaseYear"].AsNumber();
        if (!jg["coverUrl"].AsString().empty()) g.coverUrl = jg["coverUrl"].AsString();
        r.games++;

        for (auto& je : jg["editions"].Items()) {
            auto cusa = NormalizeCusa(je["cusa"].AsString());
            if (cusa.empty()) { r.errors.push_back(title + ": некорректный CUSA '" + je["cusa"].AsString() + "'"); continue; }
            Edition* e = nullptr;
            for (auto& x : g.editions) if (x.cusa == cusa) e = &x;
            if (!e) { g.editions.push_back(Edition{}); e = &g.editions.back(); e->cusa = cusa; }
            if (je.Has("region")) e->region = ParseRegion(je["region"].AsString());
            if (!je["contentId"].AsString().empty()) e->contentId = je["contentId"].AsString();
            if (je["sizeBytes"].type() == json::Value::Type::Number) e->sizeBytes = (int64_t)je["sizeBytes"].AsNumber();
            e->source = docSource;
            r.editions++;

            for (auto& jd : je["downloads"].Items()) {
                DownloadLink l;
                l.url = jd["url"].AsString();
                if (l.url.compare(0, 7, "http://") != 0 && l.url.compare(0, 8, "https://") != 0) {
                    r.errors.push_back(cusa + ": ссылка пропущена (нужен http:// или https://)");
                    continue;
                }
                l.label = jd["label"].AsString();
                l.sha256 = FoldForSearch(jd["sha256"].AsString());
                if (!l.sha256.empty() && l.sha256.size() != 64) { r.errors.push_back(cusa + ": некорректный sha256 у ссылки"); l.sha256.clear(); }
                if (jd["sizeBytes"].type() == json::Value::Type::Number) l.sizeBytes = (int64_t)jd["sizeBytes"].AsNumber();
                bool dup = false;
                for (auto& x : e->downloads) dup |= x.url == l.url;
                if (!dup) e->downloads.push_back(l);
            }

            for (auto& jl : je["languages"].Items()) {
                auto aspect = ParseAspect(jl["aspect"].AsString());
                std::string lang = FoldForSearch(jl["language"].AsString());
                if (lang.empty() || !aspect) { r.errors.push_back(cusa + ": запись о языке пропущена (нет кода или аспекта)"); continue; }
                LanguageFact f;
                f.language = lang;
                f.aspect = *aspect;
                f.present = jl["present"].AsBool();
                f.trust = ParseTrust(jl["trust"].AsString());
                f.source = jl["source"].AsString().empty() ? docSource : jl["source"].AsString();
                f.observedAt = jl["observedAt"].AsString();
                f.note = jl["note"].AsString();
                UpsertFact(*e, f);
                r.facts++;
            }
        }
    }
    r.ok = true;
    return r;
}

std::vector<const Game*> Catalog::Search(const Query& q) const {
    std::vector<const Game*> out;
    std::string text = q.text;
    text.erase(0, text.find_first_not_of(" \t"));
    text.erase(text.find_last_not_of(" \t") + 1);
    const std::string cusaExact = NormalizeCusa(text);
    std::string upper;
    for (char c : text) if (c != '-' && c != ' ') upper += (char)toupper((unsigned char)c);
    const bool cusaPrefix = cusaExact.empty() && upper.size() >= 4 && upper.compare(0, 4, "CUSA") == 0;
    const auto words = Words(FoldForSearch(text));

    for (auto& g : games_) {
        if (!text.empty()) {
            bool ok = false;
            if (!cusaExact.empty()) { for (auto& e : g.editions) ok |= e.cusa == cusaExact; }
            else if (cusaPrefix) { for (auto& e : g.editions) ok |= e.cusa.compare(0, upper.size(), upper) == 0; }
            else ok = TitleMatches(g.title, words);
            if (!ok) continue;
        }
        if (!q.genre.empty() && !Iequal(g.genre, q.genre)) continue;
        if (q.region != Region::Unknown) {
            bool ok = false;
            for (auto& e : g.editions) ok |= e.region == q.region;
            if (!ok) continue;
        }
        // Фильтры RU проверяют одно и то же издание: нельзя взять озвучку из EU, а субтитры из US.
        if (q.ruVoiceOnly || q.ruSubtitlesOnly) {
            bool ok = false;
            for (auto& e : g.editions) {
                bool v = !q.ruVoiceOnly || StatusOf(e, "ru", LanguageAspect::Voice) == VerificationStatus::Confirmed;
                bool s = !q.ruSubtitlesOnly || StatusOf(e, "ru", LanguageAspect::Subtitles) == VerificationStatus::Confirmed;
                ok |= v && s;
            }
            if (!ok) continue;
        }
        out.push_back(&g);
    }

    auto byTitle = [](const Game* a, const Game* b) { return FoldForSearch(a->title) < FoldForSearch(b->title); };
    std::stable_sort(out.begin(), out.end(), [&](const Game* a, const Game* b) {
        if (q.sort == SortOrder::Title) return byTitle(a, b);
        // Игры без года — в конце.
        if (a->releaseYear.has_value() != b->releaseYear.has_value()) return a->releaseYear.has_value();
        if (a->releaseYear != b->releaseYear)
            return q.sort == SortOrder::YearDesc ? *a->releaseYear > *b->releaseYear : *a->releaseYear < *b->releaseYear;
        return byTitle(a, b);
    });
    return out;
}

std::vector<std::string> Catalog::Genres() const {
    std::set<std::string> s;
    for (auto& g : games_) if (!g.genre.empty()) s.insert(g.genre);
    return {s.begin(), s.end()};
}

bool Catalog::SetUserVerified(const std::string& cusa, const std::string& lang, LanguageAspect aspect, bool present, const std::string& when) {
    Edition* e = FindEdition(NormalizeCusa(cusa));
    if (!e) return false;
    LanguageFact f;
    f.language = FoldForSearch(lang);
    f.aspect = aspect;
    f.present = present;
    f.trust = SourceTrust::UserVerified;
    f.source = "user";
    f.observedAt = when;
    f.note = "проверено на консоли";
    UpsertFact(*e, f);
    return true;
}

json::Value Catalog::ToJson(bool userMarksOnly) const {
    using json::Value;
    Value root = Value::MakeObject();
    root.Set("formatVersion", Value::MakeNumber(1));
    root.Set("source", Value::MakeString(userMarksOnly ? "user" : "ps4-export"));
    Value games = Value::MakeArray();
    for (auto& g : games_) {
        Value jg = Value::MakeObject();
        jg.Set("title", Value::MakeString(g.title));
        if (!g.description.empty()) jg.Set("description", Value::MakeString(g.description));
        if (!g.genre.empty()) jg.Set("genre", Value::MakeString(g.genre));
        if (g.releaseYear) jg.Set("releaseYear", Value::MakeNumber(*g.releaseYear));
        if (!g.coverUrl.empty()) jg.Set("coverUrl", Value::MakeString(g.coverUrl));
        Value eds = Value::MakeArray();
        for (auto& e : g.editions) {
            Value je = Value::MakeObject();
            if (userMarksOnly) {
                bool any = false;
                for (auto& f : e.languages) any |= f.trust == SourceTrust::UserVerified;
                if (!any) continue;
            }
            je.Set("cusa", Value::MakeString(e.cusa));
            je.Set("region", Value::MakeString(ToString(e.region)));
            if (!e.contentId.empty()) je.Set("contentId", Value::MakeString(e.contentId));
            if (e.sizeBytes) je.Set("sizeBytes", Value::MakeNumber((double)*e.sizeBytes));
            Value langs = Value::MakeArray();
            for (auto& f : e.languages) {
                if (userMarksOnly && f.trust != SourceTrust::UserVerified) continue;
                Value jl = Value::MakeObject();
                jl.Set("language", Value::MakeString(f.language));
                jl.Set("aspect", Value::MakeString(ToString(f.aspect)));
                jl.Set("present", Value::MakeBool(f.present));
                jl.Set("trust", Value::MakeString(ToString(f.trust)));
                jl.Set("source", Value::MakeString(f.source));
                if (!f.observedAt.empty()) jl.Set("observedAt", Value::MakeString(f.observedAt));
                if (!f.note.empty()) jl.Set("note", Value::MakeString(f.note));
                langs.Push(std::move(jl));
            }
            je.Set("languages", std::move(langs));
            if (!e.downloads.empty() && !userMarksOnly) {
                Value dls = Value::MakeArray();
                for (auto& d : e.downloads) {
                    Value jd = Value::MakeObject();
                    jd.Set("url", Value::MakeString(d.url));
                    if (!d.label.empty()) jd.Set("label", Value::MakeString(d.label));
                    if (!d.sha256.empty()) jd.Set("sha256", Value::MakeString(d.sha256));
                    if (d.sizeBytes) jd.Set("sizeBytes", Value::MakeNumber((double)*d.sizeBytes));
                    dls.Push(std::move(jd));
                }
                je.Set("downloads", std::move(dls));
            }
            eds.Push(std::move(je));
        }
        if (userMarksOnly && eds.Items().empty()) continue;
        jg.Set("editions", std::move(eds));
        games.Push(std::move(jg));
    }
    root.Set("games", std::move(games));
    return root;
}

}  // namespace nexus
