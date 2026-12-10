#pragma once
// Шрифт FreeType с кэшем глифов и отрисовкой UTF-8 на 32-битную поверхность SDL (XRGB/ARGB8888).
#include <SDL2/SDL.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#ifdef __PS4__
// Системная FreeType PS4 экспортирует часть функций иначе; прототипы — в proto-include.h тулчейна.
#include <proto-include.h>
#endif

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace nexus {

std::vector<uint32_t> DecodeUtf8(const std::string& s);
std::string EncodeUtf8(const std::vector<uint32_t>& cps);

class Font {
public:
    bool Load(FT_Library lib, const std::string& path, int pixelSize);
    int Draw(SDL_Surface* dst, const std::string& utf8, int x, int y, SDL_Color color, int maxWidth = -1);
    int Measure(const std::string& utf8);
    int LineHeight() const { return lineHeight_; }
    // Обрезает строку по ширине с «…».
    std::string Ellipsize(const std::string& utf8, int maxWidth);
    // Перенос по словам; не более maxLines строк (последняя — с «…» при обрезке).
    std::vector<std::string> Wrap(const std::string& utf8, int maxWidth, int maxLines);

private:
    struct Glyph {
        int w = 0, h = 0, left = 0, top = 0, advance = 0;
        std::vector<uint8_t> alpha;
    };
    const Glyph& Get(uint32_t cp);
    FT_Face face_ = nullptr;
    int lineHeight_ = 0, ascender_ = 0;
    std::unordered_map<uint32_t, Glyph> cache_;
};

}  // namespace nexus
