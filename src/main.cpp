// main.cpp
#include <iostream>
#include <fstream>
#include <string>
#include <ctime>
#include <chrono>
#include <iomanip>
#include <cstring>
#include "core/DBMS.h"
#include "parser/Parser.h"
#include "server/Server.h"
#include "server/AccessLogger.h"

using namespace std;

static string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\n\r");
    size_t end = s.find_last_not_of(" \t\n\r");
    return (start == string::npos) ? "" : s.substr(start, end - start + 1);
}

static void writeLog(const string& query,
                     const string& status,
                     int returnCode,
                     chrono::system_clock::time_point startedAt,
                     chrono::system_clock::time_point finishedAt,
                     const string& clientId = "local") {
    AccessLogEntry entry;
    entry.query = query;
    entry.clientId = clientId;
    entry.handlerId = makeHandlerId();
    entry.startedAt = startedAt;
    entry.finishedAt = finishedAt;
    entry.status = status;
    entry.returnCode = returnCode;
    AccessLogger::instance().log(entry);
}

int main(int argc, char* argv[]) {
    // Режим сервера
    if (argc == 2 && strcmp(argv[1], "--server") == 0) {
        startServer(5432);
        return 0;
    }

    DBMS dbms;

    if (argc == 1) {
        cout << "Simple DBMS v1.0\nType SQL commands (end with ;). Type 'exit' to quit.\n\n";

        string query;
        while (true) {
            cout << ">> ";
            string line;
            if (!getline(cin, line)) break;
            if (line == "exit" || line == "exit;") break;

            if (line.substr(0, 2) == ">>") {
                line = line.substr(2);
                line = trim(line);
            }

            query += line + " ";

            if (line.find(';') != string::npos) {
                auto startedAt = chrono::system_clock::now();
                try {
                    Parser::execute(query, dbms);
                    auto finishedAt = chrono::system_clock::now();
                    writeLog(trim(query), "OK", 0, startedAt, finishedAt);
                } catch (const exception& e) {
                    auto finishedAt = chrono::system_clock::now();
                    cerr << "Error: " << e.what() << endl;
                    writeLog(trim(query), "ERROR: " + string(e.what()), 1, startedAt, finishedAt);
                }
                query = "";
            }
        }
    } else {
        ifstream file(argv[1]);
        if (!file.is_open()) {
            cerr << "Cannot open file: " << argv[1] << endl;
            return 1;
        }

        string query;
        string line;
        while (getline(file, line)) {
            if (line.empty() || line[0] == '#') continue;
            query += line + " ";
            if (line.find(';') != string::npos) {
                auto startedAt = chrono::system_clock::now();
                try {
                    Parser::execute(query, dbms);
                    auto finishedAt = chrono::system_clock::now();
                    writeLog(trim(query), "OK", 0, startedAt, finishedAt, "batch");
                } catch (const exception& e) {
                    auto finishedAt = chrono::system_clock::now();
                    cerr << "Error: " << e.what() << endl;
                    writeLog(trim(query), "ERROR: " + string(e.what()), 1, startedAt, finishedAt, "batch");
                }
                query = "";
            }
        }
    }

    return 0;
}