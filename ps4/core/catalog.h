#pragma once
// Каталог игр в памяти: загрузка/объединение JSON-файлов (формат Windows-редактора, formatVersion 1),
// поиск по названию и CUSA, фильтры, сортировка, экспорт.
#include <string>
#include <vector>

#include "json.h"
#include "model.h"

namespace nexus {

enum class SortOrder { Title, YearDesc, YearAsc };

struct Query {
    std::string text;           // название (по словам, с начала слова) или CUSA (точно или по префиксу)
    std::string genre;          // пусто — все
    Region region = Region::Unknown;  // Unknown — все
    bool ruVoiceOnly = false;   // только ПОДТВЕРЖДЁННАЯ русская озвучка
    bool ruSubtitlesOnly = false;
    SortOrder sort = SortOrder::Title;
};

struct LoadReport {
    bool ok = false;
    int games = 0, editions = 0, facts = 0;
    std::vector<std::string> errors;  // не фатальные: пропущенные записи
    std::string fatal;                // ошибка формата файла
};

// Нижний регистр для поиска: ASCII и кириллица, «ё» → «е».
std::string FoldForSearch(const std::string& utf8);

class Catalog {
public:
    // Добавляет игры из JSON. Издание с уже известным CUSA обновляется (факты о языках дополняются,
    // при совпадении языка+аспекта+источника — заменяются). fallbackSource — источник, если в файле не указан.
    LoadReport LoadJson(const std::string& text, const std::string& fallbackSource);

    std::vector<const Game*> Search(const Query& q) const;
    const Game* FindByCusa(const std::string& cusa) const;
    std::vector<std::string> Genres() const;
    size_t Size() const { return games_.size(); }
    const std::vector<Game>& Games() const { return games_; }

    // Ручная отметка пользователя («я проверил»): добавляет/заменяет факт с доверием UserVerified.
    bool SetUserVerified(const std::string& cusa, const std::string& lang, LanguageAspect aspect, bool present, const std::string& when);

    // userMarksOnly — только ручные отметки пользователя (для файла user-marks.json).
    json::Value ToJson(bool userMarksOnly = false) const;

private:
    std::vector<Game> games_;
    Edition* FindEdition(const std::string& cusa, size_t* gameIndex = nullptr);
};

}  // namespace nexus
