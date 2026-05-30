#pragma once

#include "query/ast.hpp"
#include "storage/bstar_tree.hpp"
#include "storage/schema.hpp"
#include "storage/string_pool.hpp"
#include "storage/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace sp::query {

struct EvalValue {
    bool is_null = true;
    bool is_int = false;
    int64_t i = 0;
    std::string s;
};

struct IndexHint {
    bool usable = false;
    std::string column;
    enum class Mode { Eq, Range } mode = Mode::Eq;
    sp::storage::IndexKey lo;
    sp::storage::IndexKey hi;
};

EvalValue literal_to_eval(const Literal& lit, const sp::storage::TableSchema& schema,
                         const sp::storage::StringPool& pool, std::string& error);

bool eval_expr(const Expr& expr, const std::vector<sp::storage::Value>& row,
               const sp::storage::TableSchema& schema, const sp::storage::StringPool& pool,
               EvalValue& out, std::string& error);

bool eval_predicate(const Expr& expr, const std::vector<sp::storage::Value>& row,
                    const sp::storage::TableSchema& schema, const sp::storage::StringPool& pool,
                    bool& result, std::string& error);

bool extract_index_hint(const Expr* where, const sp::storage::TableSchema& schema,
                        sp::storage::StringPool& pool, IndexHint& hint, std::string& error);

}  // namespace sp::query
