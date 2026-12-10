#include "model.h"

#include <cctype>

namespace nexus {

std::string NormalizeCusa(const std::string& input) {
    std::string s;
    for (char c : input) {
        if (c == ' ' || c == '-' || c == '\t') continue;
        s += (char)toupper((unsigned char)c);
    }
    if (s.size() != 9 || s.compare(0, 4, "CUSA") != 0) return "";
    for (size_t i = 4; i < 9; i++)
        if (!isdigit((unsigned char)s[i])) return "";
    return s;
}

const char* ToString(Region r) {
    switch (r) {
        case Region::Europe: return "europe";
        case Region::America: return "america";
        case Region::Asia: return "asia";
        case Region::Japan: return "japan";
        case Region::Russia: return "russia";
        default: return "unknown";
    }
}

const char* ToString(LanguageAspect a) {
    switch (a) {
        case LanguageAspect::Voice: return "voice";
        case LanguageAspect::Subtitles: return "subtitles";
        default: return "interface";
    }
}

const char* ToString(SourceTrust t) {
    switch (t) {
        case SourceTrust::Community: return "community";
        case SourceTrust::Official: return "official";
        case SourceTrust::UserVerified: return "userVerified";
        default: return "hint";
    }
}

static std::string Lower(const std::string& s) {
    std::string o;
    for (char c : s) o += (char)tolower((unsigned char)c);
    return o;
}

Region ParseRegion(const std::string& s) {
    auto v = Lower(s);
    if (v == "europe" || v == "eu") return Region::Europe;
    if (v == "america" || v == "us" || v == "usa") return Region::America;
    if (v == "asia") return Region::Asia;
    if (v == "japan" || v == "jp") return Region::Japan;
    if (v == "russia" || v == "ru") return Region::Russia;
    return Region::Unknown;
}

std::optional<LanguageAspect> ParseAspect(const std::string& s) {
    auto v = Lower(s);
    if (v == "voice") return LanguageAspect::Voice;
    if (v == "subtitles") return LanguageAspect::Subtitles;
    if (v == "interface") return LanguageAspect::Interface;
    return std::nullopt;
}

SourceTrust ParseTrust(const std::string& s) {
    auto v = Lower(s);
    if (v == "community") return SourceTrust::Community;
    if (v == "official") return SourceTrust::Official;
    if (v == "userverified" || v == "user") return SourceTrust::UserVerified;
    return SourceTrust::Hint;  // неизвестное — самое слабое доверие
}

const char* RuLabel(VerificationStatus s) {
    switch (s) {
        case VerificationStatus::Confirmed: return "Подтверждено";
        case VerificationStatus::Absent: return "Отсутствует";
        default: return "Не подтверждено";
    }
}

const char* RuLabel(Region r) {
    switch (r) {
        case Region::Europe: return "Европа";
        case Region::America: return "Америка";
        case Region::Asia: return "Азия";
        case Region::Japan: return "Япония";
        case Region::Russia: return "Россия";
        default: return "Неизвестно";
    }
}

const char* RuLabel(LanguageAspect a) {
    switch (a) {
        case LanguageAspect::Voice: return "Озвучка";
        case LanguageAspect::Subtitles: return "Субтитры";
        default: return "Интерфейс";
    }
}

std::string RuLanguageName(const std::string& code) {
    static const struct { const char* code; const char* name; } kNames[] = {
        {"ru", "Русский"}, {"en", "Английский"}, {"de", "Немецкий"}, {"fr", "Французский"}, {"es", "Испанский"},
        {"it", "Итальянский"}, {"pl", "Польский"}, {"pt", "Португальский"}, {"ja", "Японский"}, {"zh", "Китайский"},
        {"ko", "Корейский"}, {"uk", "Украинский"}, {"tr", "Турецкий"}, {"nl", "Нидерландский"},
    };
    auto c = Lower(code);
    for (auto& n : kNames)
        if (c == n.code) return n.name;
    std::string up;
    for (char ch : code) up += (char)toupper((unsigned char)ch);
    return up;
}

}  // namespace nexus
