#pragma once
#include <SDL2/SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H
// Системная FreeType PS4 экспортирует часть функций иначе; прототипы — в proto-include.h тулчейна.
#include <proto-include.h>
#include <cstdint>
#include <string>
#include <vector>

// Декодирование UTF-8 в кодовые точки (нужно для кириллицы). Некорректные байты заменяются на U+FFFD.
std::vector<uint32_t> DecodeUtf8(const std::string& s);

// Шрифт FreeType с отрисовкой UTF-8 прямо на поверхность SDL (ARGB8888) с альфа-смешиванием.
class Font {
public:
    bool Load(FT_Library lib, const char* path, int pixelSize);
    // Возвращает ширину нарисованного текста.
    int Draw(SDL_Surface* dst, const std::string& utf8, int x, int y, SDL_Color color);
    int Measure(const std::string& utf8);
    int LineHeight() const { return lineHeight_; }
private:
    FT_Face face_ = nullptr;
    int lineHeight_ = 0;
    int ascender_ = 0;
};
