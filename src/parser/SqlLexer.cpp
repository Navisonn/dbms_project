#include "parser/SqlLexer.h"
#include <cctype>
#include <stdexcept>

SqlLexer::SqlLexer(const std::string& input) : source(input) {}

bool SqlLexer::isAtEnd() const {
    return pos >= source.size();
}

char SqlLexer::peek() const {
    if (isAtEnd()) return '\0';
    return source[pos];
}

char SqlLexer::peekNext() const {
    if (pos + 1 >= source.size()) return '\0';
    return source[pos + 1];
}

char SqlLexer::advance() {
    if (isAtEnd()) return '\0';
    char ch = source[pos++];
    if (ch == '\n') {
        ++line;
        column = 1;
    } else {
        ++column;
    }
    return ch;
}

void SqlLexer::skipWhitespace() {
    while (!isAtEnd()) {
        char ch = peek();
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            advance();
        } else {
            break;
        }
    }
}

bool SqlLexer::isIdentifierStart(char ch) const {
    unsigned char uch = static_cast<unsigned char>(ch);
    return std::isalpha(uch) || ch == '_';
}

bool SqlLexer::isIdentifierPart(char ch) const {
    unsigned char uch = static_cast<unsigned char>(ch);
    return std::isalnum(uch) || ch == '_';
}

SqlToken SqlLexer::makeToken(SqlTokenKind kind, const std::string& text, std::size_t startPos, int startLine, int startColumn) const {
    return SqlToken(kind, text, startPos, startLine, startColumn);
}

std::string SqlLexer::toUpper(const std::string& value) {
    std::string result = value;
    for (char& ch : result) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return result;
}

bool SqlLexer::isKeyword(const std::string& value) {
    static const char* keywords[] = {
        "CREATE", "DATABASE", "DROP", "USE", "TABLE", "INT", "STRING",
        "NOT_NULL", "INDEXED", "DEFAULT", "INSERT", "INTO", "VALUE", "VALUES",
        "UPDATE", "SET", "DELETE", "FROM", "SELECT", "AS", "WHERE",
        "AND", "OR", "NOT", "BETWEEN", "LIKE", "NULL", "SUM", "COUNT", "AVG",
        "REGISTER", "LOGIN", "GRANT", "USER", "GROUP", "ON", "ALL", "READ", "WRITE",
        "CREATE_TABLE", "DROP_TABLE", "DROP_DB", "CREATE_GROUP", "ADD_USER_TO_GROUP",
        "SET_DEFAULT_RIGHTS", "RUN", "CHECK", "RESULT", "METRICS", "TELEMETRY",
        "ADD_STORAGE", "REMOVE_STORAGE", "STORAGE_NODES"
    };

    std::string upper = toUpper(value);
    for (const char* keyword : keywords) {
        if (upper == keyword) return true;
    }
    return false;
}

SqlToken SqlLexer::readIdentifierOrKeyword() {
    std::size_t startPos = pos;
    int startLine = line;
    int startColumn = column;
    std::string text;

    while (!isAtEnd() && isIdentifierPart(peek())) {
        text.push_back(advance());
    }

    SqlTokenKind kind = isKeyword(text) ? SqlTokenKind::Keyword : SqlTokenKind::Identifier;
    return makeToken(kind, text, startPos, startLine, startColumn);
}

SqlToken SqlLexer::readNumber() {
    std::size_t startPos = pos;
    int startLine = line;
    int startColumn = column;
    std::string text;

    if (peek() == '-') text.push_back(advance());
    while (!isAtEnd() && std::isdigit(static_cast<unsigned char>(peek()))) {
        text.push_back(advance());
    }

    return makeToken(SqlTokenKind::Number, text, startPos, startLine, startColumn);
}

SqlToken SqlLexer::readString() {
    std::size_t startPos = pos;
    int startLine = line;
    int startColumn = column;
    std::string text;

    text.push_back(advance()); // opening quote
    bool closed = false;
    while (!isAtEnd()) {
        char ch = advance();
        text.push_back(ch);
        if (ch == '\\' && !isAtEnd()) {
            text.push_back(advance());
            continue;
        }
        if (ch == '"') {
            closed = true;
            break;
        }
    }

    if (!closed) {
        throw std::runtime_error("Unclosed string literal at line " + std::to_string(startLine));
    }
    return makeToken(SqlTokenKind::StringLiteral, text, startPos, startLine, startColumn);
}

SqlToken SqlLexer::readOperatorOrDelimiter() {
    std::size_t startPos = pos;
    int startLine = line;
    int startColumn = column;
    char ch = advance();

    if ((ch == '=' || ch == '!' || ch == '<' || ch == '>') && peek() == '=') {
        std::string op;
        op.push_back(ch);
        op.push_back(advance());
        return makeToken(SqlTokenKind::Operator, op, startPos, startLine, startColumn);
    }

    if (ch == '<' || ch == '>' || ch == '=') {
        return makeToken(SqlTokenKind::Operator, std::string(1, ch), startPos, startLine, startColumn);
    }
    if (ch == ',') return makeToken(SqlTokenKind::Comma, ",", startPos, startLine, startColumn);
    if (ch == '.') return makeToken(SqlTokenKind::Dot, ".", startPos, startLine, startColumn);
    if (ch == '|') return makeToken(SqlTokenKind::Pipe, "|", startPos, startLine, startColumn);
    if (ch == '*') return makeToken(SqlTokenKind::Star, "*", startPos, startLine, startColumn);
    if (ch == '(') return makeToken(SqlTokenKind::LeftParen, "(", startPos, startLine, startColumn);
    if (ch == ')') return makeToken(SqlTokenKind::RightParen, ")", startPos, startLine, startColumn);
    if (ch == ';') return makeToken(SqlTokenKind::Semicolon, ";", startPos, startLine, startColumn);

    return makeToken(SqlTokenKind::Unknown, std::string(1, ch), startPos, startLine, startColumn);
}

std::vector<SqlToken> SqlLexer::tokenize() {
    std::vector<SqlToken> result;

    while (!isAtEnd()) {
        skipWhitespace();
        if (isAtEnd()) break;

        char ch = peek();
        if (isIdentifierStart(ch)) {
            result.push_back(readIdentifierOrKeyword());
        } else if (std::isdigit(static_cast<unsigned char>(ch)) || (ch == '-' && std::isdigit(static_cast<unsigned char>(peekNext())))) {
            result.push_back(readNumber());
        } else if (ch == '"') {
            result.push_back(readString());
        } else {
            SqlToken token = readOperatorOrDelimiter();
            if (token.kind == SqlTokenKind::Unknown) {
                throw std::runtime_error("Unexpected character '" + token.text + "' at line " + std::to_string(token.line));
            }
            result.push_back(token);
        }
    }

    result.push_back(SqlToken(SqlTokenKind::End, "", pos, line, column));
    return result;
}
