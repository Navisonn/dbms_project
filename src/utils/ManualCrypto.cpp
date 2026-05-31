#include "utils/ManualCrypto.h"
#include <chrono>
#include "utils/ManualString.h"

unsigned long long ManualCrypto::fnv1a(const std::string& input, unsigned long long seed) {
    const unsigned long long prime = 1099511628211ULL;
    unsigned long long hash = 1469598103934665603ULL ^ seed;
    for (size_t i = 0; i < input.size(); ++i) {
        hash ^= static_cast<unsigned char>(input[i]);
        hash *= prime;
    }
    return hash;
}

unsigned long long ManualCrypto::mix(unsigned long long value) {
    value ^= value >> 33;
    value *= 0xff51afd7ed558ccdULL;
    value ^= value >> 33;
    value *= 0xc4ceb9fe1a85ec53ULL;
    value ^= value >> 33;
    return value;
}

char ManualCrypto::hexDigit(unsigned value) {
    value &= 15U;
    return value < 10 ? static_cast<char>('0' + value) : static_cast<char>('a' + value - 10);
}

unsigned long long ManualCrypto::hash64(const std::string& input) {
    return mix(fnv1a(input, 0x9e3779b97f4a7c15ULL));
}

std::string ManualCrypto::hashString(const std::string& input) {
    unsigned long long h1 = fnv1a(input, 0x9e3779b97f4a7c15ULL);
    unsigned long long h2 = fnv1a(input, h1 ^ 0x6a09e667f3bcc909ULL);
    h1 = mix(h1 ^ (h2 << 1));
    h2 = mix(h2 ^ (h1 >> 1));

    unsigned long long parts[2] = {h1, h2};
    std::string out;
    out.reserve(32);
    for (int p = 0; p < 2; ++p) {
        for (int shift = 60; shift >= 0; shift -= 4) {
            out.push_back(hexDigit(static_cast<unsigned>((parts[p] >> shift) & 15ULL)));
        }
    }
    return out;
}

std::string ManualCrypto::makeSalt(const std::string& username) {
    static unsigned long long counter = 0;
    ++counter;
    unsigned long long now = static_cast<unsigned long long>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()
    );

    std::string material = username + ":" + ManualString::unsignedToString(now) + ":" + ManualString::unsignedToString(counter);
    return hashString(material).substr(0, 32);
}
