#include "text.h"

std::vector<uint32_t> DecodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp; int extra;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c >> 5) == 0x6) { cp = c & 0x1F; extra = 1; }
        else if ((c >> 4) == 0xE) { cp = c & 0x0F; extra = 2; }
        else if ((c >> 3) == 0x1E) { cp = c & 0x07; extra = 3; }
        else { out.push_back(0xFFFD); i++; continue; }
        bool ok = true;
        for (int k = 1; k <= extra; k++) {
            if (i + k >= s.size() || (((unsigned char)s[i + k]) >> 6) != 0x2) { ok = false; break; }
            cp = (cp << 6) | (((unsigned char)s[i + k]) & 0x3F);
        }
        if (!ok) { out.push_back(0xFFFD); i++; continue; }
        out.push_back(cp);
        i += extra + 1;
    }
    return out;
}

bool Font::Load(FT_Library lib, const char* path, int pixelSize) {
    if (FT_New_Face(lib, path, 0, &face_) != 0) return false;
    if (FT_Set_Pixel_Sizes(face_, 0, pixelSize) != 0) return false;
    lineHeight_ = (int)(face_->size->metrics.height >> 6);
    ascender_ = (int)(face_->size->metrics.ascender >> 6);
    return true;
}

int Font::Measure(const std::string& utf8) {
    int w = 0;
    for (uint32_t cp : DecodeUtf8(utf8)) {
        if (FT_Load_Char(face_, cp, FT_LOAD_DEFAULT) == 0) w += (int)(face_->glyph->advance.x >> 6);
    }
    return w;
}

int Font::Draw(SDL_Surface* dst, const std::string& utf8, int x, int y, SDL_Color color) {
    int penX = x;
    uint32_t* pixels = (uint32_t*)dst->pixels;
    const int pitch = dst->pitch / 4;
    for (uint32_t cp : DecodeUtf8(utf8)) {
        if (FT_Load_Char(face_, cp, FT_LOAD_RENDER) != 0) continue;
        FT_GlyphSlot g = face_->glyph;
        const int gx = penX + g->bitmap_left;
        const int gy = y + ascender_ - g->bitmap_top;
        for (unsigned row = 0; row < g->bitmap.rows; row++) {
            const int py = gy + (int)row;
            if (py < 0 || py >= dst->h) continue;
            for (unsigned col = 0; col < g->bitmap.width; col++) {
                const int px = gx + (int)col;
                if (px < 0 || px >= dst->w) continue;
                const uint32_t a = g->bitmap.buffer[row * g->bitmap.pitch + col];
                if (a == 0) continue;
                uint32_t& p = pixels[py * pitch + px];
                const uint32_t r = ((color.r * a) + (((p >> 16) & 0xFF) * (255 - a))) / 255;
                const uint32_t gg = ((color.g * a) + (((p >> 8) & 0xFF) * (255 - a))) / 255;
                const uint32_t b = ((color.b * a) + ((p & 0xFF) * (255 - a))) / 255;
                p = 0xFF000000u | (r << 16) | (gg << 8) | b;
            }
        }
        penX += (int)(g->advance.x >> 6);
    }
    return penX - x;
}
