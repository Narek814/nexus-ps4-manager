#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace nexus::json {

const Value& Value::operator[](const std::string& key) const {
    static const Value null;
    if (type_ != Type::Object) return null;
    for (const auto& kv : obj_)
        if (kv.first == key) return kv.second;
    return null;
}

bool Value::Has(const std::string& key) const {
    if (type_ != Type::Object) return false;
    for (const auto& kv : obj_)
        if (kv.first == key) return true;
    return false;
}

void Value::Set(const std::string& key, Value v) {
    for (auto& kv : obj_)
        if (kv.first == key) { kv.second = std::move(v); return; }
    obj_.emplace_back(key, std::move(v));
}

namespace {

constexpr int kMaxDepth = 64;

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}

    ParseResult Run() {
        ParseResult r;
        SkipWs();
        if (!ParseValue(r.value, 0)) { r.error = Where() + ": " + err_; return r; }
        SkipWs();
        if (pos_ != s_.size()) { r.error = Where() + ": лишние данные после JSON"; return r; }
        r.ok = true;
        return r;
    }

private:
    const std::string& s_;
    size_t pos_ = 0;
    std::string err_;

    std::string Where() const {
        size_t line = 1, col = 1;
        for (size_t i = 0; i < pos_ && i < s_.size(); i++) {
            if (s_[i] == '\n') { line++; col = 1; } else col++;
        }
        return std::to_string(line) + ":" + std::to_string(col);
    }
    bool Fail(const char* m) { err_ = m; return false; }
    void SkipWs() { while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) pos_++; }
    bool Lit(const char* lit) {
        size_t n = 0;
        while (lit[n]) n++;
        if (s_.compare(pos_, n, lit) != 0) return false;
        pos_ += n;
        return true;
    }

    bool ParseValue(Value& out, int depth) {
        if (depth > kMaxDepth) return Fail("слишком глубокая вложенность");
        if (pos_ >= s_.size()) return Fail("неожиданный конец");
        char c = s_[pos_];
        if (c == '{') return ParseObject(out, depth);
        if (c == '[') return ParseArray(out, depth);
        if (c == '"') { std::string str; if (!ParseString(str)) return false; out = Value::MakeString(std::move(str)); return true; }
        if (c == 't') { if (!Lit("true")) return Fail("ожидалось true"); out = Value::MakeBool(true); return true; }
        if (c == 'f') { if (!Lit("false")) return Fail("ожидалось false"); out = Value::MakeBool(false); return true; }
        if (c == 'n') { if (!Lit("null")) return Fail("ожидалось null"); out = Value(); return true; }
        if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber(out);
        return Fail("неожиданный символ");
    }

    bool ParseNumber(Value& out) {
        size_t start = pos_;
        if (s_[pos_] == '-') pos_++;
        if (pos_ >= s_.size()) return Fail("некорректное число");
        if (s_[pos_] == '0') pos_++;
        else if (s_[pos_] >= '1' && s_[pos_] <= '9') { while (pos_ < s_.size() && isdigit((unsigned char)s_[pos_])) pos_++; }
        else return Fail("некорректное число");
        if (pos_ < s_.size() && s_[pos_] == '.') {
            pos_++;
            if (pos_ >= s_.size() || !isdigit((unsigned char)s_[pos_])) return Fail("некорректное число");
            while (pos_ < s_.size() && isdigit((unsigned char)s_[pos_])) pos_++;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            pos_++;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) pos_++;
            if (pos_ >= s_.size() || !isdigit((unsigned char)s_[pos_])) return Fail("некорректное число");
            while (pos_ < s_.size() && isdigit((unsigned char)s_[pos_])) pos_++;
        }
        out = Value::MakeNumber(strtod(s_.substr(start, pos_ - start).c_str(), nullptr));
        return true;
    }

    static void AppendUtf8(std::string& o, uint32_t cp) {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
        else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    }

    bool Hex4(uint32_t& v) {
        if (pos_ + 4 > s_.size()) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool ParseString(std::string& out) {
        pos_++;  // "
        while (true) {
            if (pos_ >= s_.size()) return Fail("незакрытая строка");
            char c = s_[pos_++];
            if (c == '"') return true;
            if ((unsigned char)c < 0x20) return Fail("управляющий символ в строке");
            if (c != '\\') { out += c; continue; }
            if (pos_ >= s_.size()) return Fail("незакрытая строка");
            char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp;
                    if (!Hex4(cp)) return Fail("некорректный \\u");
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        uint32_t lo;
                        if (pos_ + 2 > s_.size() || s_[pos_] != '\\' || s_[pos_ + 1] != 'u') return Fail("одиночный суррогат");
                        pos_ += 2;
                        if (!Hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return Fail("некорректная суррогатная пара");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return Fail("одиночный суррогат");
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: return Fail("неизвестная escape-последовательность");
            }
        }
    }

    bool ParseArray(Value& out, int depth) {
        out = Value::MakeArray();
        pos_++;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { pos_++; return true; }
        while (true) {
            SkipWs();
            Value item;
            if (!ParseValue(item, depth + 1)) return false;
            out.Push(std::move(item));
            SkipWs();
            if (pos_ >= s_.size()) return Fail("незакрытый массив");
            if (s_[pos_] == ',') { pos_++; continue; }
            if (s_[pos_] == ']') { pos_++; return true; }
            return Fail("ожидалась , или ]");
        }
    }

    bool ParseObject(Value& out, int depth) {
        out = Value::MakeObject();
        pos_++;
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { pos_++; return true; }
        while (true) {
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != '"') return Fail("ожидался ключ");
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') return Fail("ожидалось :");
            pos_++;
            SkipWs();
            Value v;
            if (!ParseValue(v, depth + 1)) return false;
            out.Set(key, std::move(v));
            SkipWs();
            if (pos_ >= s_.size()) return Fail("незакрытый объект");
            if (s_[pos_] == ',') { pos_++; continue; }
            if (s_[pos_] == '}') { pos_++; return true; }
            return Fail("ожидалась , или }");
        }
    }
};

void Escape(std::string& o, const std::string& s) {
    o += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char buf[8]; snprintf(buf, sizeof buf, "\\u%04x", c); o += buf; }
                else o += (char)c;  // UTF-8 пишем как есть
        }
    }
    o += '"';
}

void Write(std::string& o, const Value& v, bool pretty, int indent) {
    auto nl = [&](int lvl) { if (pretty) { o += '\n'; o.append((size_t)lvl * 2, ' '); } };
    switch (v.type()) {
        case Value::Type::Null: o += "null"; break;
        case Value::Type::Bool: o += v.AsBool() ? "true" : "false"; break;
        case Value::Type::Number: {
            double d = v.AsNumber();
            char buf[32];
            if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 9e15) snprintf(buf, sizeof buf, "%lld", (long long)d);
            else if (std::isfinite(d)) snprintf(buf, sizeof buf, "%.17g", d);
            else snprintf(buf, sizeof buf, "null");
            o += buf;
            break;
        }
        case Value::Type::String: Escape(o, v.AsString()); break;
        case Value::Type::Array: {
            if (v.Items().empty()) { o += "[]"; break; }
            o += '[';
            for (size_t i = 0; i < v.Items().size(); i++) {
                if (i) o += ',';
                nl(indent + 1);
                Write(o, v.Items()[i], pretty, indent + 1);
            }
            nl(indent);
            o += ']';
            break;
        }
        case Value::Type::Object: {
            if (v.Members().empty()) { o += "{}"; break; }
            o += '{';
            for (size_t i = 0; i < v.Members().size(); i++) {
                if (i) o += ',';
                nl(indent + 1);
                Escape(o, v.Members()[i].first);
                o += pretty ? ": " : ":";
                Write(o, v.Members()[i].second, pretty, indent + 1);
            }
            nl(indent);
            o += '}';
            break;
        }
    }
}

}  // namespace

ParseResult Parse(const std::string& text) { return Parser(text).Run(); }

std::string Serialize(const Value& v, bool pretty) {
    std::string o;
    Write(o, v, pretty, 0);
    return o;
}

}  // namespace nexus::json
