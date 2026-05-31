#pragma once
#include <string>

class ManualCrypto {
public:
    static std::string hashString(const std::string& input);
    static std::string makeSalt(const std::string& username);
    static unsigned long long hash64(const std::string& input);

private:
    static unsigned long long fnv1a(const std::string& input, unsigned long long seed);
    static unsigned long long mix(unsigned long long value);
    static char hexDigit(unsigned value);
};
