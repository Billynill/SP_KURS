#include "storage/types.hpp"

namespace sp::storage {

Value Value::make_null() { return {}; }

Value Value::make_int(int64_t v) {
    Value x;
    x.i = v;
    return x;
}

Value Value::make_string_ref(uint32_t ref) {
    Value x;
    x.str_ref = ref;
    return x;
}

bool Value::is_null() const { return !i && !str_ref; }

ColumnType Value::type() const {
    if (str_ref) return ColumnType::String;
    return ColumnType::Int;
}

}  // namespace sp::storage
