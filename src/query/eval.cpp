#include "query/eval.hpp"

#include "storage/bstar_tree.hpp"

#include <regex>

namespace sp::query {
namespace {

int compare_eval(const EvalValue& a, const EvalValue& b) {
    if (a.is_null && b.is_null) return 0;
    if (a.is_null) return -1;
    if (b.is_null) return 1;
    if (a.is_int && b.is_int) {
        if (a.i < b.i) return -1;
        if (a.i > b.i) return 1;
        return 0;
    }
    if (!a.is_int && !b.is_int) return a.s.compare(b.s);
    return a.is_int ? -1 : 1;
}

bool eval_cmp(CompareOp op, const EvalValue& l, const EvalValue& r) {
    const int c = compare_eval(l, r);
    switch (op) {
        case CompareOp::Eq: return c == 0;
        case CompareOp::Ne: return c != 0;
        case CompareOp::Lt: return c < 0;
        case CompareOp::Gt: return c > 0;
        case CompareOp::Le: return c <= 0;
        case CompareOp::Ge: return c >= 0;
    }
    return false;
}

EvalValue eval_value_from_storage(const sp::storage::Value& v, const sp::storage::StringPool& pool) {
    EvalValue ev;
    if (v.is_null()) return ev;
    ev.is_null = false;
    if (v.i) {
        ev.is_int = true;
        ev.i = *v.i;
    } else if (v.str_ref) {
        ev.is_int = false;
        ev.s = pool.resolve(*v.str_ref);
    }
    return ev;
}

bool try_index_from_expr(const Expr& expr, const sp::storage::TableSchema& schema,
                         sp::storage::StringPool& pool, IndexHint& hint) {
    if (expr.kind != Expr::Kind::Binary || expr.binary.op != BinaryExpr::Op::Cmp) return false;
    const Expr* col_expr = nullptr;
    const Expr* val_expr = nullptr;
    if (expr.binary.left->kind == Expr::Kind::Column &&
        expr.binary.right->kind == Expr::Kind::Literal) {
        col_expr = expr.binary.left.get();
        val_expr = expr.binary.right.get();
    } else if (expr.binary.right->kind == Expr::Kind::Column &&
               expr.binary.left->kind == Expr::Kind::Literal) {
        col_expr = expr.binary.right.get();
        val_expr = expr.binary.left.get();
        // flip comparison — only handle col on left for eq/range
        if (expr.binary.cmp != CompareOp::Eq) return false;
    } else {
        return false;
    }
    const auto* col_def = schema.find_column(col_expr->column.name);
    if (!col_def || !sp::storage::has_modifier(col_def->modifiers, sp::storage::ColumnModifier::Indexed))
        return false;

    std::string err;
    EvalValue ev = literal_to_eval(val_expr->lit, schema, pool, err);
    if (!err.empty() || ev.is_null) return false;

    sp::storage::Value sv;
    if (ev.is_int) sv = sp::storage::Value::make_int(ev.i);
    else sv = sp::storage::Value::make_string_ref(pool.intern(ev.s));

    hint.usable = true;
    hint.column = col_expr->column.name;
    hint.lo = sp::storage::IndexKey::from_value(sv, col_def->type);

    if (expr.binary.cmp == CompareOp::Eq) {
        hint.mode = IndexHint::Mode::Eq;
        hint.hi = hint.lo;
        return true;
    }
    return false;
}

bool try_between_index(const Expr& expr, const sp::storage::TableSchema& schema,
                       sp::storage::StringPool& pool, IndexHint& hint) {
    if (expr.kind != Expr::Kind::Binary || expr.binary.op != BinaryExpr::Op::Between) return false;
    if (expr.binary.left->kind != Expr::Kind::Column) return false;
    const auto* col_def = schema.find_column(expr.binary.left->column.name);
    if (!col_def || !sp::storage::has_modifier(col_def->modifiers, sp::storage::ColumnModifier::Indexed))
        return false;
    if (expr.binary.right->kind != Expr::Kind::Literal ||
        !expr.binary.between_hi || expr.binary.between_hi->kind != Expr::Kind::Literal) {
        return false;
    }
    std::string err;
    auto lo = literal_to_eval(expr.binary.right->lit, schema, pool, err);
    auto hi = literal_to_eval(expr.binary.between_hi->lit, schema, pool, err);
    if (!err.empty() || lo.is_null || hi.is_null) return false;
    sp::storage::Value lo_v = lo.is_int ? sp::storage::Value::make_int(lo.i)
                                          : sp::storage::Value::make_string_ref(pool.intern(lo.s));
    sp::storage::Value hi_v = hi.is_int ? sp::storage::Value::make_int(hi.i)
                                          : sp::storage::Value::make_string_ref(pool.intern(hi.s));
    hint.usable = true;
    hint.column = expr.binary.left->column.name;
    hint.mode = IndexHint::Mode::Range;
    hint.lo = sp::storage::IndexKey::from_value(lo_v, col_def->type);
    hint.hi = sp::storage::IndexKey::from_value(hi_v, col_def->type);
    return true;
}

}  // namespace

EvalValue literal_to_eval(const Literal& lit, const sp::storage::TableSchema& schema,
                          const sp::storage::StringPool& pool, std::string& error) {
    (void)schema;
    EvalValue ev;
    if (lit.is_null) return ev;
    ev.is_null = false;
    if (lit.is_int) {
        ev.is_int = true;
        ev.i = lit.i;
    } else {
        ev.is_int = false;
        ev.s = lit.s;
    }
    return ev;
}

bool eval_expr(const Expr& expr, const std::vector<sp::storage::Value>& row,
               const sp::storage::TableSchema& schema, const sp::storage::StringPool& pool,
               EvalValue& out, std::string& error) {
    switch (expr.kind) {
        case Expr::Kind::Column: {
            const int idx = schema.column_index(expr.column.name);
            if (idx < 0) {
                error = "unknown column: " + expr.column.name;
                return false;
            }
            out = eval_value_from_storage(row[static_cast<std::size_t>(idx)], pool);
            return true;
        }
        case Expr::Kind::Literal:
            out = literal_to_eval(expr.lit, schema, pool, error);
            return error.empty();
        case Expr::Kind::Paren:
            return eval_expr(*expr.inner, row, schema, pool, out, error);
        case Expr::Kind::Binary:
            error = "expression in scalar context must be column or literal";
            return false;
    }
    return false;
}

bool eval_predicate(const Expr& expr, const std::vector<sp::storage::Value>& row,
                    const sp::storage::TableSchema& schema, const sp::storage::StringPool& pool,
                    bool& result, std::string& error) {
    if (expr.kind == Expr::Kind::Paren) return eval_predicate(*expr.inner, row, schema, pool, result, error);
    if (expr.kind != Expr::Kind::Binary) {
        error = "invalid predicate";
        return false;
    }
    const auto& b = expr.binary;
    if (b.op == BinaryExpr::Op::And) {
        bool l = false, r = false;
        if (!eval_predicate(*b.left, row, schema, pool, l, error)) return false;
        if (!l) {
            result = false;
            return true;
        }
        if (!eval_predicate(*b.right, row, schema, pool, r, error)) return false;
        result = l && r;
        return true;
    }
    if (b.op == BinaryExpr::Op::Or) {
        bool l = false, r = false;
        if (!eval_predicate(*b.left, row, schema, pool, l, error)) return false;
        if (l) {
            result = true;
            return true;
        }
        if (!eval_predicate(*b.right, row, schema, pool, r, error)) return false;
        result = l || r;
        return true;
    }
    EvalValue left, right;
    if (!eval_expr(*b.left, row, schema, pool, left, error)) return false;
    if (!eval_expr(*b.right, row, schema, pool, right, error)) return false;
    if (b.op == BinaryExpr::Op::Cmp) {
        result = eval_cmp(b.cmp, left, right);
        return true;
    }
    if (b.op == BinaryExpr::Op::Between) {
        EvalValue hi;
        if (!eval_expr(*b.between_hi, row, schema, pool, hi, error)) return false;
        const int lo_c = compare_eval(left, right);
        const int hi_c = compare_eval(left, hi);
        result = lo_c >= 0 && hi_c < 0;
        return true;
    }
    if (b.op == BinaryExpr::Op::Like) {
        if (left.is_null || right.is_null || left.is_int != right.is_int) {
            result = false;
            return true;
        }
        try {
            std::regex re(right.s);
            result = std::regex_search(left.s, re);
        } catch (const std::regex_error& e) {
            error = std::string("invalid regex: ") + e.what();
            return false;
        }
        return true;
    }
    error = "unknown predicate";
    return false;
}

bool extract_index_hint(const Expr* where, const sp::storage::TableSchema& schema,
                        sp::storage::StringPool& pool, IndexHint& hint, std::string& error) {
    (void)error;
    if (!where) return true;
    if (where->kind == Expr::Kind::Paren)
        return extract_index_hint(where->inner.get(), schema, pool, hint, error);
    if (where->kind == Expr::Kind::Binary && where->binary.op == BinaryExpr::Op::And) {
        if (extract_index_hint(where->binary.left.get(), schema, pool, hint, error) && hint.usable)
            return true;
        return extract_index_hint(where->binary.right.get(), schema, pool, hint, error);
    }
    if (where->kind == Expr::Kind::Binary) {
        if (try_index_from_expr(*where, schema, pool, hint)) return true;
        if (try_between_index(*where, schema, pool, hint)) return true;
    }
    return true;
}

}  // namespace sp::query
