#pragma once

#include "storage/types.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sp::query {

enum class CompareOp { Eq, Ne, Lt, Gt, Le, Ge };

enum class AggregateFn { Sum, Count, Avg };

struct Expr;

struct ColumnRef {
    std::string name;
};

struct Literal {
    bool is_null = false;
    bool is_int = false;
    int64_t i = 0;
    std::string s;
};

struct BinaryExpr {
    enum class Op { And, Or, Cmp, Between, Like };
    Op op = Op::Cmp;
    CompareOp cmp = CompareOp::Eq;
    std::unique_ptr<Expr> left;
    std::unique_ptr<Expr> right;
    std::unique_ptr<Expr> between_hi;  // BETWEEN: [lo, hi)
};

struct Expr {
    enum class Kind { Column, Literal, Binary, Paren };
    Kind kind = Kind::Literal;
    ColumnRef column;
    Literal lit;
    BinaryExpr binary;
    std::unique_ptr<Expr> inner;  // paren
};

struct SelectItem {
    enum class Kind { All, Column, Aggregate };
    Kind kind = Kind::All;
    std::string column;
    AggregateFn agg = AggregateFn::Count;
    std::string alias;
};

struct ColumnSpec {
    std::string name;
    sp::storage::ColumnType type = sp::storage::ColumnType::Int;
    sp::storage::ColumnModifier modifiers = sp::storage::ColumnModifier::None;
    std::optional<Literal> default_value;
};

struct QualifiedName {
    std::optional<std::string> database;
    std::string name;
};

enum class PermissionKind {
    Read,
    Write,
    CreateTable,
    DropTable,
    DropDatabase,
};

struct GrantTarget {
    bool is_group = false;
    std::string name;
};

struct Statement {
    enum class Kind {
        CreateDatabase,
        DropDatabase,
        Use,
        CreateTable,
        DropTable,
        Insert,
        Update,
        Delete,
        Select,
        Login,
        Logout,
        Auth,
        CreateUser,
        CreateGroup,
        AddUserToGroup,
        Grant,
        Revoke,
        SetDefault,
    };
    Kind kind = Kind::CreateDatabase;

    std::string database_name;
    std::string table_name;
    QualifiedName qualified_table;

    std::vector<ColumnSpec> columns;
    std::vector<std::string> insert_columns;
    std::vector<std::vector<Literal>> insert_rows;

    std::vector<std::pair<std::string, Literal>> assignments;
    std::unique_ptr<Expr> where;

    std::vector<SelectItem> select_list;

    // RBAC
    std::string username;
    std::string password;
    std::string group_name;
    std::string jwt_token;
    PermissionKind permission = PermissionKind::Read;
    GrantTarget grant_target;
    std::optional<std::string> grant_table;
};

struct Script {
    std::vector<Statement> statements;
};

Expr make_column(std::string name);
Expr make_literal(Literal lit);
Expr make_binary(BinaryExpr b);
Expr make_paren(std::unique_ptr<Expr> inner);

}  // namespace sp::query
