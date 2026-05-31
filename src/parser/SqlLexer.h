#pragma once

#include "parser/SqlToken.h"
#include <string>
#include <vector>

// Ручной SQL lexer. Он отвечает только за разбиение строки на токены:
// идентификаторы, ключевые слова, числа, строки, операторы и разделители.
class SqlLexer {
public:
    explicit SqlLexer(const std::string& input);

    std::vector<SqlToken> tokenize();
    static std::string toUpper(const std::string& value);
    static bool isKeyword(const std::string& value);

private:
    const std::string source;
    std::size_t pos = 0;
    int line = 1;
    int column = 1;

    bool isAtEnd() const;
    char peek() const;
    char peekNext() const;
    char advance();

    void skipWhitespace();
    SqlToken readIdentifierOrKeyword();
    SqlToken readNumber();
    SqlToken readString();
    SqlToken readOperatorOrDelimiter();

    bool isIdentifierStart(char ch) const;
    bool isIdentifierPart(char ch) const;
    SqlToken makeToken(SqlTokenKind kind, const std::string& text, std::size_t startPos, int startLine, int startColumn) const;
};
