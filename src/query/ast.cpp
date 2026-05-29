#include "query/ast.hpp"

namespace sp::query {

Expr make_column(std::string name) {
    Expr e;
    e.kind = Expr::Kind::Column;
    e.column.name = std::move(name);
    return e;
}

Expr make_literal(Literal lit) {
    Expr e;
    e.kind = Expr::Kind::Literal;
    e.lit = std::move(lit);
    return e;
}

Expr make_binary(BinaryExpr b) {
    Expr e;
    e.kind = Expr::Kind::Binary;
    e.binary = std::move(b);
    return e;
}

Expr make_paren(std::unique_ptr<Expr> inner) {
    Expr e;
    e.kind = Expr::Kind::Paren;
    e.inner = std::move(inner);
    return e;
}

}  // namespace sp::query
