#pragma once

#include "query/ast.hpp"
#include "storage/system_catalog.hpp"

#include <string>

namespace sp::query {

class SemanticValidator {
public:
    explicit SemanticValidator(const sp::storage::SystemCatalog& catalog);

    bool validate(const Statement& stmt, std::string& error) const;

private:
    const sp::storage::SystemCatalog& catalog_;

    bool validate_expr(const Expr& expr, const sp::storage::TableSchema* schema,
                       std::string& error) const;
    bool validate_where(const Expr* where, const sp::storage::TableSchema& schema,
                        std::string& error) const;
    bool validate_select_list(const std::vector<SelectItem>& items,
                                const sp::storage::TableSchema& schema, std::string& error) const;
    static bool valid_entity_name(const std::string& name, std::string& error);
    static bool literal_matches_type(const Literal& lit, sp::storage::ColumnType type,
                                     std::string& error);
};

}  // namespace sp::query
