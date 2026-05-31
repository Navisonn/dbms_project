#include "server/Server.h"
#include <cstdlib>
#include <iostream>
#include "utils/ManualString.h"
#include <string>

int main(int argc, char* argv[]) {
    int port = 5432;
    if (argc >= 2) {
        try {
            ManualString::parseInt(argv[1], port);
        } catch (...) {
            std::cerr << "Usage: db_server [port]\n";
            return 1;
        }
    }

    startServer(port);
    return 0;
}
