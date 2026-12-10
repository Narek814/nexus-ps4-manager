#include "localization.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace nexus {

static std::string Lower(const std::string& s) {
    std::string o;
    for (char c : s) o += (char)tolower((unsigned char)c);
    return o;
}

static VerificationStatus FromPresent(bool p) { return p ? VerificationStatus::Confirmed : VerificationStatus::Absent; }

VerificationStatus Resolve(const std::vector<LanguageFact>& all) {
    std::vector<const LanguageFact*> facts;
    for (auto& f : all)
        if (f.trust > SourceTrust::Hint) facts.push_back(&f);
    if (facts.empty()) return VerificationStatus::Unconfirmed;

    const LanguageFact* user = nullptr;
    for (auto* f : facts)
        if (f->trust == SourceTrust::UserVerified && (!user || f->observedAt > user->observedAt)) user = f;
    if (user) return FromPresent(user->present);

    std::vector<const LanguageFact*> official;
    for (auto* f : facts)
        if (f->trust == SourceTrust::Official) official.push_back(f);
    if (!official.empty()) {
        for (auto* f : official)
            if (f->present != official[0]->present) return VerificationStatus::Unconfirmed;
        return FromPresent(official[0]->present);
    }

    std::set<std::string> yes, no;
    for (auto* f : facts) (f->present ? yes : no).insert(f->source);
    if (yes.size() >= 2 && no.empty()) return VerificationStatus::Confirmed;
    if (no.size() >= 2 && yes.empty()) return VerificationStatus::Absent;
    return VerificationStatus::Unconfirmed;
}

VerificationStatus StatusOf(const Edition& e, const std::string& lang, LanguageAspect aspect) {
    std::vector<LanguageFact> sel;
    const auto l = Lower(lang);
    for (auto& f : e.languages)
        if (f.aspect == aspect && Lower(f.language) == l) sel.push_back(f);
    return Resolve(sel);
}

VerificationStatus BestStatus(const Game& g, const std::string& lang, LanguageAspect aspect) {
    if (g.editions.empty()) return VerificationStatus::Unconfirmed;
    bool allAbsent = true;
    for (auto& e : g.editions) {
        auto s = StatusOf(e, lang, aspect);
        if (s == VerificationStatus::Confirmed) return s;
        if (s != VerificationStatus::Absent) allAbsent = false;
    }
    return allAbsent ? VerificationStatus::Absent : VerificationStatus::Unconfirmed;
}

std::vector<LanguageVerdict> Summarize(const Edition& e) {
    std::vector<LanguageVerdict> out;
    std::set<std::pair<std::string, int>> keys;
    for (auto& f : e.languages) keys.insert({Lower(f.language), (int)f.aspect});
    for (auto& k : keys) {
        LanguageVerdict v{k.first, (LanguageAspect)k.second, StatusOf(e, k.first, (LanguageAspect)k.second), {}};
        std::set<std::string> src;
        for (auto& f : e.languages)
            if (Lower(f.language) == k.first && (int)f.aspect == k.second) src.insert(f.source);
        v.sources.assign(src.begin(), src.end());
        out.push_back(std::move(v));
    }
    return out;
}

}  // namespace nexus
