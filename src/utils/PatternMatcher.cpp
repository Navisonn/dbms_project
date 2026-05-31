#include "utils/PatternMatcher.h"

static bool charEquals(char a, char b) {
    return a == b;
}

bool PatternMatcher::matches(const std::string& text, const std::string& pattern) {
    if (!pattern.empty() && pattern[0] == '^') {
        return matchFrom(text, 0, pattern, 1);
    }

    for (size_t start = 0; start <= text.size(); ++start) {
        if (matchFrom(text, start, pattern, 0)) return true;
    }
    return false;
}

bool PatternMatcher::matchFrom(const std::string& text, size_t ti,
                               const std::string& pattern, size_t pi) {
    if (pi >= pattern.size()) return true;

    if (pattern[pi] == '$' && pi + 1 == pattern.size()) {
        return ti == text.size();
    }

    size_t nextPi = pi;
    bool currentMatches = false;
    if (ti < text.size()) {
        currentMatches = singleTokenMatches(text[ti], pattern, pi, nextPi);
    } else {
        // Проверяем только конец строки. Обычные токены без символа текста не совпадают.
        nextPi = pi + 1;
        currentMatches = false;
    }

    bool hasQuantifier = nextPi < pattern.size() &&
                         (pattern[nextPi] == '*' || pattern[nextPi] == '+' || pattern[nextPi] == '?');
    if (!hasQuantifier) {
        if (!currentMatches) return false;
        return matchFrom(text, ti + 1, pattern, nextPi);
    }

    char quantifier = pattern[nextPi];
    size_t afterQuantifier = nextPi + 1;

    if (quantifier == '?') {
        if (matchFrom(text, ti, pattern, afterQuantifier)) return true;
        return currentMatches && matchFrom(text, ti + 1, pattern, afterQuantifier);
    }

    size_t maxTi = ti;
    while (maxTi < text.size()) {
        size_t tmpNext = pi;
        if (!singleTokenMatches(text[maxTi], pattern, pi, tmpNext)) break;
        ++maxTi;
    }

    size_t minTi = (quantifier == '+') ? ti + 1 : ti;
    if (minTi > maxTi) return false;

    // Жадный перебор вручную: сначала пробуем большее количество символов.
    for (size_t candidate = maxTi + 1; candidate > minTi; --candidate) {
        size_t realCandidate = candidate - 1;
        if (matchFrom(text, realCandidate, pattern, afterQuantifier)) return true;
    }
    return false;
}

bool PatternMatcher::singleTokenMatches(char textChar,
                                        const std::string& pattern,
                                        size_t pi,
                                        size_t& nextPi) {
    if (pi >= pattern.size()) return false;

    if (pattern[pi] == '.') {
        nextPi = pi + 1;
        return true;
    }

    if (pattern[pi] == '\\') {
        if (pi + 1 >= pattern.size()) {
            nextPi = pi + 1;
            return charEquals(textChar, '\\');
        }
        nextPi = pi + 2;
        return charEquals(textChar, pattern[pi + 1]);
    }

    if (pattern[pi] == '[') {
        size_t end = pi;
        bool ok = classMatches(textChar, pattern, pi, end);
        nextPi = end + 1;
        return ok;
    }

    nextPi = pi + 1;
    return charEquals(textChar, pattern[pi]);
}

bool PatternMatcher::classMatches(char textChar,
                                  const std::string& pattern,
                                  size_t classBegin,
                                  size_t& classEnd) {
    size_t i = classBegin + 1;
    bool inverted = false;
    if (i < pattern.size() && pattern[i] == '^') {
        inverted = true;
        ++i;
    }

    bool matched = false;
    while (i < pattern.size() && pattern[i] != ']') {
        if (i + 2 < pattern.size() && pattern[i + 1] == '-' && pattern[i + 2] != ']') {
            char left = pattern[i];
            char right = pattern[i + 2];
            if (left <= textChar && textChar <= right) matched = true;
            i += 3;
        } else {
            if (pattern[i] == textChar) matched = true;
            ++i;
        }
    }

    classEnd = i < pattern.size() ? i : pattern.size() - 1;
    return inverted ? !matched : matched;
}
