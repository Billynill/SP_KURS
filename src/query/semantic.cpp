#include "query/semantic.hpp"

#include "storage/table.hpp"

#include <unordered_set>

namespace sp::query {
namespace {

bool is_valid_name_char(char c, bool first) {
    if (first) return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

}  // namespace

SemanticValidator::SemanticValidator(const sp::storage::SystemCatalog& catalog) : catalog_(catalog) {}

bool SemanticValidator::valid_entity_name(const std::string& name, std::string& error) {
    if (name.empty()) {
        error = "empty identifier";
        return false;
    }
    if (std::isdigit(static_cast<unsigned char>(name[0]))) {
        error = "identifier cannot start with a digit: " + name;
        return false;
    }
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (!is_valid_name_char(name[i], i == 0)) {
            error = "invalid identifier: " + name;
            return false;
        }
    }
    return true;
}

bool SemanticValidator::literal_matches_type(const Literal& lit, sp::storage::ColumnType type,
                                             std::string& error) {
    if (lit.is_null) return true;
    if (type == sp::storage::ColumnType::Int && !lit.is_int) {
        error = "type mismatch: expected integer literal";
        return false;
    }
    if (type == sp::storage::ColumnType::String && lit.is_int) {
        error = "type mismatch: expected string literal";
        return false;
    }
    return true;
}

bool SemanticValidator::validate_expr(const Expr& expr, const sp::storage::TableSchema* schema,
                                      std::string& error) const {
    switch (expr.kind) {
        case Expr::Kind::Column:
            if (!schema) return true;
            if (schema->column_index(expr.column.name) < 0) {
                error = "unknown column in expression: " + expr.column.name;
                return false;
            }
            return true;
        case Expr::Kind::Literal:
            return true;
        case Expr::Kind::Paren:
            return validate_expr(*expr.inner, schema, error);
        case Expr::Kind::Binary: {
            const auto& b = expr.binary;
            if (b.op == BinaryExpr::Op::And || b.op == BinaryExpr::Op::Or) {
                return validate_expr(*b.left, schema, error) && validate_expr(*b.right, schema, error);
            }
            if (!validate_expr(*b.left, schema, error)) return false;
            if (!validate_expr(*b.right, schema, error)) return false;
            if (b.op == BinaryExpr::Op::Between && b.between_hi) {
                return validate_expr(*b.between_hi, schema, error);
            }
            return true;
        }
    }
    return true;
}

bool SemanticValidator::validate_where(const Expr* where, const sp::storage::TableSchema& schema,
                                       std::string& error) const {
    if (!where) return true;
    return validate_expr(*where, &schema, error);
}

bool SemanticValidator::validate_select_list(const std::vector<SelectItem>& items,
                                             const sp::storage::TableSchema& schema,
                                             std::string& error) const {
    if (items.empty()) {
        error = "empty SELECT list";
        return false;
    }
    bool saw_star = false;
    bool saw_other = false;
    for (const auto& item : items) {
        if (item.kind == SelectItem::Kind::All) {
            saw_star = true;
            continue;
        }
        saw_other = true;
        const int idx = schema.column_index(item.column);
        if (idx < 0) {
            error = "unknown column: " + item.column;
            return false;
        }
        const auto& col = schema.columns[static_cast<std::size_t>(idx)];
        if (item.kind == SelectItem::Kind::Aggregate) {
            if (item.agg == AggregateFn::Sum || item.agg == AggregateFn::Avg) {
                if (col.type != sp::storage::ColumnType::Int) {
                    error = "SUM/AVG require integer column: " + item.column;
                    return false;
                }
            }
        }
        if (!item.alias.empty() && !valid_entity_name(item.alias, error)) return false;
    }
    if (saw_star && saw_other) {
        error = "SELECT cannot combine * with other columns";
        return false;
    }
    return true;
}

bool SemanticValidator::validate(const Statement& stmt, std::string& error) const {
    switch (stmt.kind) {
        case Statement::Kind::CreateDatabase:
        case Statement::Kind::DropDatabase:
        case Statement::Kind::Use:
            return valid_entity_name(stmt.database_name, error);
        case Statement::Kind::CreateTable: {
            if (!valid_entity_name(stmt.table_name, error)) return false;
            if (!catalog_.active_database()) {
                error = "no database selected: USE database";
                return false;
            }
            if (catalog_.active_database()->has_table(stmt.table_name)) {
                error = "table already exists: " + stmt.table_name;
                return false;
            }
            std::unordered_set<std::string> names;
            for (const auto& c : stmt.columns) {
                if (!valid_entity_name(c.name, error)) return false;
                if (!names.insert(c.name).second) {
                    error = "duplicate column: " + c.name;
                    return false;
                }
                if (c.default_value &&
                    !literal_matches_type(*c.default_value, c.type, error)) {
                    return false;
                }
            }
            if (stmt.columns.empty()) {
                error = "table must have at least one column";
                return false;
            }
            return true;
        }
        case Statement::Kind::DropTable: {
            if (!valid_entity_name(stmt.qualified_table.name, error)) return false;
            return true;
        }
        case Statement::Kind::Insert: {
            if (!valid_entity_name(stmt.qualified_table.name, error)) return false;
            if (stmt.insert_columns.empty()) {
                error = "INSERT requires column list";
                return false;
            }
            for (const auto& row : stmt.insert_rows) {
                if (row.size() != stmt.insert_columns.size()) {
                    error = "INSERT value count does not match column count";
                    return false;
                }
            }
            const std::string dbn = stmt.qualified_table.database.value_or("");
            const sp::storage::Database* db =
                dbn.empty() ? catalog_.active_database() : catalog_.get_database(dbn);
            if (!db) {
                error = dbn.empty() ? "no database selected: USE database"
                                    : "database not found: " + dbn;
                return false;
            }
            const auto* t = db->get_table(stmt.qualified_table.name);
            if (!t) {
                error = "table not found: " + stmt.qualified_table.name;
                return false;
            }
            const auto& schema = t->schema();
            for (const auto& col : stmt.insert_columns) {
                const int idx = schema.column_index(col);
                if (idx < 0) {
                    error = "unknown column: " + col;
                    return false;
                }
            }
            for (const auto& row : stmt.insert_rows) {
                for (std::size_t i = 0; i < stmt.insert_columns.size(); ++i) {
                    const int idx = schema.column_index(stmt.insert_columns[i]);
                    if (!literal_matches_type(row[i], schema.columns[static_cast<std::size_t>(idx)].type,
                                              error)) {
                        return false;
                    }
                }
            }
            return true;
        }
        case Statement::Kind::Update: {
            if (!valid_entity_name(stmt.qualified_table.name, error)) return false;
            const std::string dbn = stmt.qualified_table.database.value_or("");
            const sp::storage::Database* db =
                dbn.empty() ? catalog_.active_database() : catalog_.get_database(dbn);
            if (!db) {
                error = dbn.empty() ? "no database selected: USE database"
                                    : "database not found: " + dbn;
                return false;
            }
            const auto* t = db->get_table(stmt.qualified_table.name);
            if (!t) {
                error = "table not found: " + stmt.qualified_table.name;
                return false;
            }
            const auto& schema = t->schema();
            for (const auto& [col, lit] : stmt.assignments) {
                const int idx = schema.column_index(col);
                if (idx < 0) {
                    error = "unknown column: " + col;
                    return false;
                }
                if (!literal_matches_type(lit, schema.columns[static_cast<std::size_t>(idx)].type,
                                          error)) {
                    return false;
                }
            }
            return validate_where(stmt.where.get(), schema, error);
        }
        case Statement::Kind::Delete: {
            if (!valid_entity_name(stmt.qualified_table.name, error)) return false;
            const std::string dbn = stmt.qualified_table.database.value_or("");
            const sp::storage::Database* db =
                dbn.empty() ? catalog_.active_database() : catalog_.get_database(dbn);
            if (!db) {
                error = dbn.empty() ? "no database selected: USE database"
                                    : "database not found: " + dbn;
                return false;
            }
            const auto* t = db->get_table(stmt.qualified_table.name);
            if (!t) {
                error = "table not found: " + stmt.qualified_table.name;
                return false;
            }
            return validate_where(stmt.where.get(), t->schema(), error);
        }
        case Statement::Kind::Select: {
            if (!valid_entity_name(stmt.qualified_table.name, error)) return false;
            const std::string dbn = stmt.qualified_table.database.value_or("");
            const sp::storage::Database* db =
                dbn.empty() ? catalog_.active_database() : catalog_.get_database(dbn);
            if (!db) {
                error = dbn.empty() ? "no database selected: USE database"
                                    : "database not found: " + dbn;
                return false;
            }
            const auto* t = db->get_table(stmt.qualified_table.name);
            if (!t) {
                error = "table not found: " + stmt.qualified_table.name;
                return false;
            }
            const auto& schema = t->schema();
            if (!validate_select_list(stmt.select_list, schema, error)) return false;
            return validate_where(stmt.where.get(), schema, error);
        }
        case Statement::Kind::Login:
        case Statement::Kind::Logout:
        case Statement::Kind::Auth:
        case Statement::Kind::CreateUser:
        case Statement::Kind::CreateGroup:
        case Statement::Kind::AddUserToGroup:
        case Statement::Kind::Grant:
        case Statement::Kind::Revoke:
        case Statement::Kind::SetDefault:
            return true;
    }
    return true;
}

}  // namespace sp::query
