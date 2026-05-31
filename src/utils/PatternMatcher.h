#pragma once
#include <string>

class PatternMatcher {
public:
    static bool matches(const std::string& text, const std::string& pattern);

private:
    static bool matchFrom(const std::string& text, size_t ti,
                          const std::string& pattern, size_t pi);
    static bool singleTokenMatches(char textChar,
                                   const std::string& pattern,
                                   size_t pi,
                                   size_t& nextPi);
    static bool classMatches(char textChar,
                             const std::string& pattern,
                             size_t classBegin,
                             size_t& classEnd);
};
