#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace nexus {

class Sha256 {
public:
    Sha256();
    void Update(const void* data, size_t len);
    std::string HexDigest();  // нижний регистр, 64 символа; после вызова объект не используется

private:
    void Block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t buf_[64];
    size_t bufLen_ = 0;
    uint64_t total_ = 0;
};

std::string Sha256Hex(const std::string& data);

// Хэш файла; progress (0..1) вызывается периодически, вернув false — прерывает. Пустая строка при ошибке/отмене.
std::string Sha256File(const std::string& path, bool (*progress)(double, void*) = nullptr, void* user = nullptr);

}  // namespace nexus
