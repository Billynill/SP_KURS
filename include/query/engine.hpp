#pragma once

#include "query/ast.hpp"
#include "query/rbac/auth_store.hpp"
#include "query/rbac/jwt.hpp"
#include "storage/system_catalog.hpp"

#include <filesystem>
#include <optional>
#include <string>

namespace sp::query {

struct ExecutionResult {
    bool ok = false;
    std::string output;  // JSON for SELECT, messages otherwise
    std::string error;
};

class QueryEngine {
public:
    QueryEngine(std::filesystem::path data_root, std::string jwt_secret);

    ExecutionResult execute_script(const std::string& source);
    ExecutionResult execute_line(const std::string& line);

private:
    sp::storage::SystemCatalog catalog_;
    rbac::AuthStore auth_;
    rbac::JwtService jwt_;
    std::optional<std::string> session_user_;
    std::string jwt_token_;

    ExecutionResult execute_statement(const Statement& stmt);
    bool authorize(const Statement& stmt, std::string& error) const;
    rbac::PermissionContext perm_ctx(const Statement& stmt) const;

    sp::storage::Database* resolve_db(const Statement& stmt, std::string& error);
    bool ensure_database(const std::optional<std::string>& db_name, std::string& error);
    sp::storage::Table* resolve_table(const QualifiedName& qn, std::string& error);

    static sp::storage::Value literal_to_value(const Literal& lit, sp::storage::ColumnType type,
                                               sp::storage::StringPool& pool, std::string& error);
    static sp::storage::ColumnModifier parse_modifiers(const ColumnSpec& col);
};

}  // namespace sp::query
