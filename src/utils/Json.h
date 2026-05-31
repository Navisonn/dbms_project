#pragma once
#include "core/Table.h"
#include <vector>

void printJSON(const Table& table, const std::vector<Row>& rows);
void printJSON(const Table& table);  // все строки