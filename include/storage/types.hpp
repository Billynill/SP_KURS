#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace sp::storage {

enum class ColumnType { Int, String };

enum class ColumnModifier {
    None = 0,
    NotNull = 1,
    Indexed = 2,  // implies unique + NOT NULL
    HasDefault = 4
};

inline ColumnModifier operator|(ColumnModifier a, ColumnModifier b) {
    return static_cast<ColumnModifier>(static_cast<int>(a) | static_cast<int>(b));
}

inline bool has_modifier(ColumnModifier flags, ColumnModifier m) {
    return (static_cast<int>(flags) & static_cast<int>(m)) != 0;
}

struct Value {
    std::optional<int64_t> i;
    std::optional<uint32_t> str_ref;  // intern pool id

    static Value make_null();
    static Value make_int(int64_t v);
    static Value make_string_ref(uint32_t ref);

    bool is_null() const;
    ColumnType type() const;
};

struct StorageError {
    std::string message;
};

using StorageResult = std::variant<std::monostate, StorageError>;

inline bool is_ok(const StorageResult& r) { return std::holds_alternative<std::monostate>(r); }
inline std::string error_message(const StorageResult& r) {
    return std::holds_alternative<StorageError>(r) ? std::get<StorageError>(r).message : "";
}

}  // namespace sp::storage
