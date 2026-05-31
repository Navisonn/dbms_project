#pragma once

#include <cstddef>
#include <string>
#include <thread>

// Небольшой набор ручных строковых функций для курсового проекта.
// Идея: не тащить тяжелые форматтеры/stringstream там, где нужна простая операция.
namespace ManualString {
    std::string intToString(long long value);
    std::string unsignedToString(unsigned long long value);
    std::string doubleToString(double value, int precision = 2);
    bool parseInt(const std::string& text, int& out);
    bool parseUnsignedLongLong(const std::string& text, unsigned long long& out);
    std::string jsonEscape(const std::string& value);
    std::string threadIdToString(std::thread::id id);
    std::string trim(const std::string& value);
    bool endsWith(const std::string& value, const std::string& suffix);
}
