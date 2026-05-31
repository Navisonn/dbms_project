#include "utils/ManualString.h"

#include <cstdio>
#include <functional>

namespace ManualString {

std::string unsignedToString(unsigned long long value) {
    char buf[32];
    int pos = 31;
    buf[pos] = '\0';
    if (value == 0) {
        buf[--pos] = '0';
    } else {
        while (value > 0 && pos > 0) {
            buf[--pos] = static_cast<char>('0' + (value % 10));
            value /= 10;
        }
    }
    return std::string(&buf[pos]);
}

std::string intToString(long long value) {
    if (value < 0) {
        return "-" + unsignedToString(static_cast<unsigned long long>(-value));
    }
    return unsignedToString(static_cast<unsigned long long>(value));
}

std::string doubleToString(double value, int precision) {
    if (precision < 0) precision = 0;
    if (precision > 6) precision = 6;

    char format[16];
    std::snprintf(format, sizeof(format), "%%.%df", precision);

    char buf[96];
    std::snprintf(buf, sizeof(buf), format, value);
    return std::string(buf);
}

bool parseInt(const std::string& text, int& out) {
    if (text.empty()) return false;
    long long sign = 1;
    std::size_t i = 0;
    if (text[0] == '-') {
        sign = -1;
        i = 1;
        if (i == text.size()) return false;
    }

    long long value = 0;
    for (; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        value = value * 10 + (text[i] - '0');
    }
    out = static_cast<int>(value * sign);
    return true;
}

bool parseUnsignedLongLong(const std::string& text, unsigned long long& out) {
    if (text.empty()) return false;
    unsigned long long value = 0;
    for (char ch : text) {
        if (ch < '0' || ch > '9') return false;
        value = value * 10ULL + static_cast<unsigned long long>(ch - '0');
    }
    out = value;
    return true;
}

std::string jsonEscape(const std::string& value) {
    std::string result;
    result.reserve(value.size() + 8);
    for (char ch : value) {
        if (ch == '\\') result += "\\\\";
        else if (ch == '"') result += "\\\"";
        else if (ch == '\n') result += "\\n";
        else if (ch == '\r') result += "\\r";
        else if (ch == '\t') result += "\\t";
        else result += ch;
    }
    return result;
}

std::string threadIdToString(std::thread::id id) {
    // Стандарт не требует числового thread::id, поэтому используем стабильный hash,
    // но без stringstream/форматтеров.
    std::size_t raw = std::hash<std::thread::id>{}(id);
    return "thread-" + unsignedToString(static_cast<unsigned long long>(raw));
}

std::string trim(const std::string& value) {
    std::size_t left = 0;
    while (left < value.size() && (value[left] == ' ' || value[left] == '\t' || value[left] == '\n' || value[left] == '\r')) {
        ++left;
    }

    std::size_t right = value.size();
    while (right > left) {
        char ch = value[right - 1];
        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') break;
        --right;
    }
    return value.substr(left, right - left);
}

bool endsWith(const std::string& value, const std::string& suffix) {
    if (suffix.size() > value.size()) return false;
    std::size_t offset = value.size() - suffix.size();
    for (std::size_t i = 0; i < suffix.size(); ++i) {
        if (value[offset + i] != suffix[i]) return false;
    }
    return true;
}

} // namespace ManualString
