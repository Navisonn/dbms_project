// Json.cpp
#include "Json.h"
#include <iostream>

static void printRow(const Table& table, const Row& row, bool last) {
    std::cout << "  { ";
    for (size_t i = 0; i < table.columns.size(); ++i) {
        std::cout << "\"" << table.columns[i].name << "\": ";
        std::visit([&](auto&& arg) {
            using T = std::decay_t<decltype(arg)>;
            if constexpr (std::is_same_v<T, int>)
                std::cout << arg;
            else if constexpr (std::is_same_v<T, std::string>)
                std::cout << "\"" << arg << "\"";
            else
                std::cout << "null";
        }, row.values[i]);

        if (i != table.columns.size() - 1)
            std::cout << ", ";
    }
    std::cout << " }";
    if (!last) std::cout << ",";
    std::cout << "\n";
}

void printJSON(const Table& table, const std::vector<Row>& rows) {
    std::cout << "[\n";
    for (size_t i = 0; i < rows.size(); ++i) {
        std::cout << "  { ";
        for (size_t j = 0; j < table.columns.size(); ++j) {
            std::cout << "\"" << table.columns[j].name << "\": ";
            std::visit([&](auto&& arg) {
                using T = std::decay_t<decltype(arg)>;
                if constexpr (std::is_same_v<T, int>)
                    std::cout << arg;
                else if constexpr (std::is_same_v<T, InternString>)
                    std::cout << "\"" << *arg << "\"";
                else
                    std::cout << "null";
            }, rows[i].values[j]);

            if (j != table.columns.size() - 1)
                std::cout << ", ";
        }
        std::cout << " }";
        if (i != rows.size() - 1) std::cout << ",";
        std::cout << "\n";
    }
    std::cout << "]\n";
}

void printJSON(const Table& table) {
    printJSON(table, table.rows);
}