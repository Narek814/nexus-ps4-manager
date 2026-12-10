#include "font.h"

namespace nexus {

std::vector<uint32_t> DecodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp;
        int extra;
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
        i += (size_t)extra + 1;
    }
    return out;
}

std::string EncodeUtf8(const std::vector<uint32_t>& cps) {
    std::string o;
    for (uint32_t cp : cps) {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
        else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    }
    return o;
}

bool Font::Load(FT_Library lib, const std::string& path, int pixelSize) {
    if (FT_New_Face(lib, path.c_str(), 0, &face_) != 0) return false;
    if (FT_Set_Pixel_Sizes(face_, 0, (FT_UInt)pixelSize) != 0) return false;
    lineHeight_ = (int)(face_->size->metrics.height >> 6);
    ascender_ = (int)(face_->size->metrics.ascender >> 6);
    return true;
}

const Font::Glyph& Font::Get(uint32_t cp) {
    auto it = cache_.find(cp);
    if (it != cache_.end()) return it->second;
    Glyph g;
    if (FT_Load_Char(face_, cp, FT_LOAD_RENDER) == 0) {
        FT_GlyphSlot s = face_->glyph;
        g.w = (int)s->bitmap.width;
        g.h = (int)s->bitmap.rows;
        g.left = s->bitmap_left;
        g.top = s->bitmap_top;
        g.advance = (int)(s->advance.x >> 6);
        g.alpha.resize((size_t)g.w * g.h);
        for (int r = 0; r < g.h; r++)
            for (int c = 0; c < g.w; c++) g.alpha[(size_t)r * g.w + c] = s->bitmap.buffer[r * s->bitmap.pitch + c];
    }
    return cache_.emplace(cp, std::move(g)).first->second;
}

int Font::Measure(const std::string& utf8) {
    int w = 0;
    for (uint32_t cp : DecodeUtf8(utf8)) w += Get(cp).advance;
    return w;
}

std::string Font::Ellipsize(const std::string& utf8, int maxWidth) {
    if (Measure(utf8) <= maxWidth) return utf8;
    auto cps = DecodeUtf8(utf8);
    const int dots = Get(0x2026).advance;
    int w = 0;
    size_t n = 0;
    for (; n < cps.size(); n++) {
        int a = Get(cps[n]).advance;
        if (w + a + dots > maxWidth) break;
        w += a;
    }
    cps.resize(n);
    while (!cps.empty() && cps.back() == ' ') cps.pop_back();
    cps.push_back(0x2026);
    return EncodeUtf8(cps);
}

std::vector<std::string> Font::Wrap(const std::string& utf8, int maxWidth, int maxLines) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        std::string cand = line.empty() ? word : line + " " + word;
        if (Measure(cand) <= maxWidth || line.empty()) line = cand;
        else { lines.push_back(line); line = word; }
        word.clear();
    };
    for (char c : utf8) {
        if (c == ' ' || c == '\n') {
            flushWord();
            if (c == '\n') { lines.push_back(line); line.clear(); }
        } else word += c;
    }
    flushWord();
    if (!line.empty()) lines.push_back(line);
    for (auto& l : lines) l = Ellipsize(l, maxWidth);
    if ((int)lines.size() > maxLines) {
        lines.resize((size_t)maxLines);
        // Последняя строка всегда заканчивается многоточием.
        auto cps = DecodeUtf8(lines.back());
        while (!cps.empty() && Measure(EncodeUtf8(cps) + "…") > maxWidth) cps.pop_back();
        while (!cps.empty() && (cps.back() == ' ' || cps.back() == 0x2026)) cps.pop_back();
        lines.back() = EncodeUtf8(cps) + "…";
    }
    return lines;
}

int Font::Draw(SDL_Surface* dst, const std::string& utf8, int x, int y, SDL_Color color, int maxWidth) {
    const std::string text = maxWidth > 0 ? Ellipsize(utf8, maxWidth) : utf8;
    int penX = x;
    uint32_t* pixels = (uint32_t*)dst->pixels;
    const int pitch = dst->pitch / 4;
    const SDL_Rect& clip = dst->clip_rect;
    for (uint32_t cp : DecodeUtf8(text)) {
        const Glyph& g = Get(cp);
        const int gx = penX + g.left, gy = y + ascender_ - g.top;
        for (int r = 0; r < g.h; r++) {
            const int py = gy + r;
            if (py < clip.y || py >= clip.y + clip.h) continue;
            for (int c = 0; c < g.w; c++) {
                const int px = gx + c;
                if (px < clip.x || px >= clip.x + clip.w) continue;
                const uint32_t a = g.alpha[(size_t)r * g.w + c];
                if (a == 0) continue;
                uint32_t& p = pixels[py * pitch + px];
                const uint32_t rr = (color.r * a + ((p >> 16) & 0xFF) * (255 - a)) / 255;
                const uint32_t gg = (color.g * a + ((p >> 8) & 0xFF) * (255 - a)) / 255;
                const uint32_t bb = (color.b * a + (p & 0xFF) * (255 - a)) / 255;
                p = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
            }
        }
        penX += g.advance;
    }
    return penX - x;
}

}  // namespace nexus
