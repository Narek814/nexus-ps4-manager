#pragma once
// Минимальный JSON (RFC 8259) без исключений и сторонних зависимостей — собирается и на PS4, и на Linux.
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nexus::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    static Value MakeBool(bool b) { Value v; v.type_ = Type::Bool; v.bool_ = b; return v; }
    static Value MakeNumber(double d) { Value v; v.type_ = Type::Number; v.num_ = d; return v; }
    static Value MakeString(std::string s) { Value v; v.type_ = Type::String; v.str_ = std::move(s); return v; }
    static Value MakeArray() { Value v; v.type_ = Type::Array; return v; }
    static Value MakeObject() { Value v; v.type_ = Type::Object; return v; }

    Type type() const { return type_; }
    bool IsNull() const { return type_ == Type::Null; }
    bool IsObject() const { return type_ == Type::Object; }
    bool IsArray() const { return type_ == Type::Array; }

    bool AsBool(bool def = false) const { return type_ == Type::Bool ? bool_ : def; }
    double AsNumber(double def = 0) const { return type_ == Type::Number ? num_ : def; }
    const std::string& AsString() const { static const std::string empty; return type_ == Type::String ? str_ : empty; }
    const std::vector<Value>& Items() const { return arr_; }
    const std::vector<std::pair<std::string, Value>>& Members() const { return obj_; }

    // Поиск члена объекта; для отсутствующего возвращает Null.
    const Value& operator[](const std::string& key) const;
    bool Has(const std::string& key) const;

    void Push(Value v) { arr_.push_back(std::move(v)); }
    void Set(const std::string& key, Value v);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    std::vector<Value> arr_;
    std::vector<std::pair<std::string, Value>> obj_;  // порядок ключей сохраняется
};

struct ParseResult {
    Value value;
    bool ok = false;
    std::string error;  // "строка:столбец: описание"
};

ParseResult Parse(const std::string& text);
std::string Serialize(const Value& v, bool pretty = true);

}  // namespace nexus::json
