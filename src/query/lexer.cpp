#include "query/lexer.hpp"

#include <cctype>
#include <unordered_map>

namespace sp::query {
namespace {

bool has_mixed_case(std::string_view s) {
    bool upper = false;
    bool lower = false;
    for (char c : s) {
        if (std::isupper(static_cast<unsigned char>(c))) upper = true;
        if (std::islower(static_cast<unsigned char>(c))) lower = true;
    }
    return upper && lower;
}

const std::unordered_map<std::string, TokenKind>& keywords() {
    static const std::unordered_map<std::string, TokenKind> k = {
        {"CREATE", TokenKind::KwCreate},     {"DROP", TokenKind::KwDrop},
        {"USE", TokenKind::KwUse},           {"DATABASE", TokenKind::KwDatabase},
        {"TABLE", TokenKind::KwTable},       {"INSERT", TokenKind::KwInsert},
        {"INTO", TokenKind::KwInto},         {"VALUE", TokenKind::KwValue},
        {"UPDATE", TokenKind::KwUpdate},     {"SET", TokenKind::KwSet},
        {"DELETE", TokenKind::KwDelete},     {"FROM", TokenKind::KwFrom},
        {"SELECT", TokenKind::KwSelect},     {"WHERE", TokenKind::KwWhere},
        {"AS", TokenKind::KwAs},             {"NOT", TokenKind::KwNot},
        {"NULL", TokenKind::KwNull},         {"INDEXED", TokenKind::KwIndexed},
        {"DEFAULT", TokenKind::KwDefault},   {"BETWEEN", TokenKind::KwBetween},
        {"LIKE", TokenKind::KwLike},         {"AND", TokenKind::KwAnd},
        {"OR", TokenKind::KwOr},             {"INT", TokenKind::KwInt},
        {"STRING", TokenKind::KwString},     {"SUM", TokenKind::KwSum},
        {"COUNT", TokenKind::KwCount},       {"AVG", TokenKind::KwAvg},
        {"LOGIN", TokenKind::KwLogin},       {"LOGOUT", TokenKind::KwLogout},
        {"PASSWORD", TokenKind::KwPassword}, {"USER", TokenKind::KwUser},
        {"GROUP", TokenKind::KwGroup},       {"GRANT", TokenKind::KwGrant},
        {"REVOKE", TokenKind::KwRevoke},     {"TO", TokenKind::KwTo},
        {"ON", TokenKind::KwOn},             {"READ", TokenKind::KwRead},
        {"WRITE", TokenKind::KwWrite},       {"AUTH", TokenKind::KwAuth},
        {"ADD", TokenKind::KwAdd},
        {"SET", TokenKind::KwSet},
        {"FOR", TokenKind::KwFor},
    };
    return k;
}

std::string to_upper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

}  // namespace

Lexer::Lexer(std::string source) : src_(std::move(source)) {}

bool Lexer::at_end() const { return pos_ >= src_.size(); }

char Lexer::peek() const { return at_end() ? '\0' : src_[pos_]; }

char Lexer::advance() {
    if (at_end()) return '\0';
    char c = src_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

void Lexer::skip_ws_and_comments() {
    while (!at_end()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
            continue;
        }
        if (c == '-' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '-') {
            while (!at_end() && peek() != '\n') advance();
            continue;
        }
        break;
    }
}

Token Lexer::make_token(TokenKind kind, std::string text) {
    Token t;
    t.kind = kind;
    t.text = std::move(text);
    t.line = line_;
    t.column = col_;
    return t;
}

std::vector<Token> Lexer::tokenize(std::string& error) {
    std::vector<Token> tokens;
    while (!at_end()) {
        skip_ws_and_comments();
        if (at_end()) break;
        const std::size_t start_line = line_;
        const std::size_t start_col = col_;
        char c = peek();

        if (c == '"') {
            advance();
            std::string s;
            while (!at_end() && peek() != '"') {
                if (peek() == '\\') {
                    advance();
                    if (at_end()) break;
                    s.push_back(advance());
                } else {
                    s.push_back(advance());
                }
            }
            if (at_end() || peek() != '"') {
                error = "unterminated string at line " + std::to_string(start_line);
                return {};
            }
            advance();
            auto t = make_token(TokenKind::StringLit, s);
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c))) {
            advance();
            int64_t val = c - '0';
            while (!at_end() && std::isdigit(static_cast<unsigned char>(peek()))) {
                val = val * 10 + (advance() - '0');
            }
            auto t = make_token(TokenKind::IntLit);
            t.int_value = val;
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }

        if (c == '*' || c == ',' || c == ';' || c == '.' || c == '(' || c == ')') {
            advance();
            TokenKind k = TokenKind::End;
            switch (c) {
                case '*': k = TokenKind::Star; break;
                case ',': k = TokenKind::Comma; break;
                case ';': k = TokenKind::Semicolon; break;
                case '.': k = TokenKind::Dot; break;
                case '(': k = TokenKind::LParen; break;
                case ')': k = TokenKind::RParen; break;
                default: break;
            }
            auto t = make_token(k, std::string(1, c));
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }

        if (c == '=' && pos_ < src_.size() && src_[pos_] == '=') {
            advance();
            advance();
            auto t = make_token(TokenKind::Eq, "==");
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }
        if (c == '!' && pos_ < src_.size() && src_[pos_] == '=') {
            advance();
            advance();
            auto t = make_token(TokenKind::Ne, "!=");
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }
        if (c == '<' && pos_ < src_.size() && src_[pos_] == '=') {
            advance();
            advance();
            auto t = make_token(TokenKind::Le, "<=");
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }
        if (c == '>' && pos_ < src_.size() && src_[pos_] == '=') {
            advance();
            advance();
            auto t = make_token(TokenKind::Ge, ">=");
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }
        if (c == '<') {
            advance();
            auto t = make_token(TokenKind::Lt, "<");
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }
        if (c == '>') {
            advance();
            auto t = make_token(TokenKind::Gt, ">");
            t.line = start_line;
            t.column = start_col;
            tokens.push_back(std::move(t));
            continue;
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::string word;
            word.push_back(advance());
            while (!at_end() &&
                   (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')) {
                word.push_back(advance());
            }
            const auto upper = to_upper(word);
            const auto& kw = keywords();
            auto it = kw.find(upper);
            if (it != kw.end()) {
                if (has_mixed_case(word)) {
                    error = "mixed case in keyword at line " + std::to_string(start_line) + ": " +
                            word;
                    return {};
                }
                auto t = make_token(it->second, upper);
                t.line = start_line;
                t.column = start_col;
                tokens.push_back(std::move(t));
            } else {
                if (!word.empty() && std::isdigit(static_cast<unsigned char>(word[0]))) {
                    error = "identifier cannot start with digit at line " +
                            std::to_string(start_line);
                    return {};
                }
                auto t = make_token(TokenKind::Identifier, word);
                t.line = start_line;
                t.column = start_col;
                tokens.push_back(std::move(t));
            }
            continue;
        }

        error = "unexpected character at line " + std::to_string(start_line) + ": " +
                std::string(1, c);
        return {};
    }
    tokens.push_back(make_token(TokenKind::End));
    return tokens;
}

}  // namespace sp::query
