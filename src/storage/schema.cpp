#include "storage/schema.hpp"
#include "storage/string_pool.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace sp::storage {
namespace {

constexpr char kMagic[] = {'S', 'P', 'S', 'C'};

void write_u32(std::ostream& o, uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); }
void write_i32(std::ostream& o, int32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); }
void write_i64(std::ostream& o, int64_t v) { o.write(reinterpret_cast<const char*>(&v), 8); }
bool read_u32(std::istream& i, uint32_t& v) {
    i.read(reinterpret_cast<char*>(&v), 4);
    return static_cast<bool>(i);
}
bool read_i32(std::istream& i, int32_t& v) {
    i.read(reinterpret_cast<char*>(&v), 4);
    return static_cast<bool>(i);
}
bool read_i64(std::istream& i, int64_t& v) {
    i.read(reinterpret_cast<char*>(&v), 8);
    return static_cast<bool>(i);
}

void write_string(std::ostream& o, const std::string& s) {
    write_u32(o, static_cast<uint32_t>(s.size()));
    o.write(s.data(), static_cast<std::streamsize>(s.size()));
}
bool read_string(std::istream& i, std::string& s) {
    uint32_t len = 0;
    if (!read_u32(i, len)) return false;
    s.resize(len);
    i.read(s.data(), static_cast<std::streamsize>(len));
    return static_cast<bool>(i);
}

void write_value(std::ostream& o, const Value& v) {
    const uint8_t is_null = v.is_null() ? 1 : 0;
    o.write(reinterpret_cast<const char*>(&is_null), 1);
    if (!is_null) {
        if (v.str_ref) {
            const uint8_t tag = 1;
            o.write(reinterpret_cast<const char*>(&tag), 1);
            write_u32(o, *v.str_ref);
        } else {
            const uint8_t tag = 0;
            o.write(reinterpret_cast<const char*>(&tag), 1);
            write_i64(o, *v.i);
        }
    }
}

bool read_value(std::istream& i, Value& v) {
    uint8_t is_null = 0;
    i.read(reinterpret_cast<char*>(&is_null), 1);
    if (!i) return false;
    if (is_null) {
        v = Value::make_null();
        return true;
    }
    uint8_t tag = 0;
    i.read(reinterpret_cast<char*>(&tag), 1);
    if (tag == 1) {
        uint32_t ref = 0;
        if (!read_u32(i, ref)) return false;
        v = Value::make_string_ref(ref);
    } else {
        int64_t x = 0;
        if (!read_i64(i, x)) return false;
        v = Value::make_int(x);
    }
    return true;
}

}  // namespace

int TableSchema::column_index(const std::string& name) const {
    for (std::size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

const ColumnDef* TableSchema::find_column(const std::string& name) const {
    const int idx = column_index(name);
    return idx >= 0 ? &columns[static_cast<std::size_t>(idx)] : nullptr;
}

std::vector<int> TableSchema::indexed_columns() const {
    std::vector<int> out;
    for (std::size_t i = 0; i < columns.size(); ++i) {
        if (has_modifier(columns[i].modifiers, ColumnModifier::Indexed)) out.push_back(static_cast<int>(i));
    }
    return out;
}

StorageResult TableSchema::validate_row(const std::vector<Value>& values, const StringPool& pool,
                                        bool partial_insert) const {
    if (!partial_insert && values.size() != columns.size()) {
        return StorageError{"column count mismatch"};
    }
    const std::size_t n = std::min(values.size(), columns.size());
    for (std::size_t i = 0; i < n; ++i) {
        const auto& col = columns[i];
        const auto& v = values[i];
        if (v.is_null()) {
            if (has_modifier(col.modifiers, ColumnModifier::NotNull) ||
                has_modifier(col.modifiers, ColumnModifier::Indexed)) {
                return StorageError{"NULL not allowed for column " + col.name};
            }
            continue;
        }
        if (col.type == ColumnType::Int && !v.i) {
            return StorageError{"type mismatch: expected int in " + col.name};
        }
        if (col.type == ColumnType::String) {
            if (!v.str_ref || !pool.contains(*v.str_ref)) {
                return StorageError{"invalid string reference in " + col.name};
            }
        }
    }
    return std::monostate{};
}

StorageResult TableSchema::intern_string_defaults(StringPool& pool) {
    for (auto& c : columns) {
        if (!c.default_value || c.type != ColumnType::String) continue;
        if (c.default_value->str_ref) continue;
        if (c.default_value->i) {
            const std::string s = std::to_string(*c.default_value->i);
            c.default_value = Value::make_string_ref(pool.intern(s));
        }
    }
    return std::monostate{};
}

StorageResult TableSchema::apply_defaults(std::vector<Value>& values, StringPool& pool) const {
    if (values.size() < columns.size()) values.resize(columns.size());
    for (std::size_t i = 0; i < columns.size(); ++i) {
        if (!values[i].is_null()) continue;
        const auto& col = columns[i];
        if (col.default_value) {
            values[i] = *col.default_value;
            if (col.type == ColumnType::String && values[i].str_ref &&
                !pool.contains(*values[i].str_ref)) {
                return StorageError{"invalid default string ref for " + col.name};
            }
            continue;
        }
        if (has_modifier(col.modifiers, ColumnModifier::NotNull) ||
            has_modifier(col.modifiers, ColumnModifier::Indexed)) {
            return StorageError{"missing required value for column " + col.name};
        }
    }
    return validate_row(values, pool, false);
}

StorageResult TableSchema::save(const std::filesystem::path& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) return StorageError{"cannot write schema"};
    out.write(kMagic, 4);
    write_string(out, table_name);
    write_u32(out, static_cast<uint32_t>(columns.size()));
    for (const auto& c : columns) {
        write_string(out, c.name);
        write_i32(out, static_cast<int32_t>(c.type));
        write_i32(out, static_cast<int32_t>(c.modifiers));
        const uint8_t has_def = c.default_value ? 1 : 0;
        out.write(reinterpret_cast<const char*>(&has_def), 1);
        if (c.default_value) write_value(out, *c.default_value);
    }
    return std::monostate{};
}

StorageResult TableSchema::load(const std::filesystem::path& path, TableSchema& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return StorageError{"cannot read schema"};
    char magic[4]{};
    in.read(magic, 4);
    if (std::string(magic, 4) != std::string(kMagic, 4)) return StorageError{"invalid schema magic"};
    if (!read_string(in, out.table_name)) return StorageError{"corrupt schema"};
    uint32_t col_count = 0;
    if (!read_u32(in, col_count)) return StorageError{"corrupt schema"};
    out.columns.clear();
    out.columns.reserve(col_count);
    for (uint32_t i = 0; i < col_count; ++i) {
        ColumnDef c;
        if (!read_string(in, c.name)) return StorageError{"corrupt schema"};
        int32_t t = 0, m = 0;
        if (!read_i32(in, t) || !read_i32(in, m)) return StorageError{"corrupt schema"};
        c.type = static_cast<ColumnType>(t);
        c.modifiers = static_cast<ColumnModifier>(m);
        uint8_t has_def = 0;
        in.read(reinterpret_cast<char*>(&has_def), 1);
        if (has_def) {
            Value dv;
            if (!read_value(in, dv)) return StorageError{"corrupt schema"};
            c.default_value = dv;
        }
        out.columns.push_back(std::move(c));
    }
    return std::monostate{};
}

}  // namespace sp::storage
