#pragma once

#include "storage/types.hpp"

#include <filesystem>

namespace sp::storage { class StringPool; }
#include <string>
#include <vector>

namespace sp::storage {

struct ColumnDef {
    std::string name;
    ColumnType type = ColumnType::Int;
    ColumnModifier modifiers = ColumnModifier::None;
    std::optional<Value> default_value;
};

struct TableSchema {
    std::string table_name;
    std::vector<ColumnDef> columns;

    int column_index(const std::string& name) const;
    const ColumnDef* find_column(const std::string& name) const;
    std::vector<int> indexed_columns() const;

    StorageResult validate_row(const std::vector<Value>& values,
                               const StringPool& pool,
                               bool partial_insert) const;
    StorageResult apply_defaults(std::vector<Value>& values, StringPool& pool) const;
    StorageResult intern_string_defaults(StringPool& pool);

    StorageResult save(const std::filesystem::path& path) const;
    static StorageResult load(const std::filesystem::path& path, TableSchema& out);
};

}  // namespace sp::storage
