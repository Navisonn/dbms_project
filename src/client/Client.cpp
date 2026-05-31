#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include "utils/ManualString.h"

#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

std::string trim(const std::string& s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

int connectToServer(const std::string& host, int port) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) throw std::runtime_error("Cannot create socket");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        hostent* he = gethostbyname(host.c_str());
        if (!he) {
            close(sock);
            throw std::runtime_error("Cannot resolve host: " + host);
        }
        std::memcpy(&addr.sin_addr, he->h_addr_list[0], static_cast<size_t>(he->h_length));
    }

    if (connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        close(sock);
        throw std::runtime_error("Cannot connect to " + host + ":" + ManualString::intToString(port));
    }
    return sock;
}

void sendAll(int sock, const std::string& data) {
    const char* ptr = data.c_str();
    size_t left = data.size();
    while (left > 0) {
        ssize_t sent = send(sock, ptr, left, 0);
        if (sent <= 0) throw std::runtime_error("Connection lost while sending request");
        ptr += sent;
        left -= static_cast<size_t>(sent);
    }
}

std::string readResponse(int sock) {
    char buffer[16384];
    ssize_t n = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (n <= 0) throw std::runtime_error("Connection closed by server");
    buffer[n] = '\0';
    return std::string(buffer);
}

bool startsWithTokenLine(const std::string& response, std::string& token) {
    const std::string prefix = "Token:";
    std::istringstream in(response);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.rfind(prefix, 0) == 0) {
            token = trim(line.substr(prefix.size()));
            return !token.empty();
        }
    }
    return false;
}

void printHelp() {
    std::cout
        << "Commands:\n"
        << "  REGISTER <user> <password>;       create account\n"
        << "  LOGIN <user> <password>;          get JWT and auto AUTH it\n"
        << "  AUTH <jwt>;                       authenticate current TCP session\n"
        << "  Any supported SQL command ending with ;\n"
        << "  exit                              disconnect\n\n";
}

} // namespace

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    int port = 5432;

    if (argc >= 2) host = argv[1];
    if (argc >= 3) {
        try {
            ManualString::parseInt(argv[2], port);
        } catch (...) {
            std::cerr << "Usage: db_client [host] [port]\n";
            return 1;
        }
    }

    try {
        int sock = connectToServer(host, port);
        std::cout << "Connected to DBMS server at " << host << ":" << port << "\n";
        printHelp();

        std::string pending;
        while (true) {
            std::cout << "db> ";
            std::string line;
            if (!std::getline(std::cin, line)) break;

            std::string lineTrimmed = trim(line);
            if (lineTrimmed == "exit" || lineTrimmed == "quit") {
                sendAll(sock, "exit\n");
                std::cout << readResponse(sock);
                break;
            }
            if (lineTrimmed.empty()) continue;

            pending += line + " ";

            // SQL-like commands are complete at semicolon. PING is accepted without semicolon.
            if (pending.find(';') == std::string::npos && trim(pending) != "PING") {
                continue;
            }

            std::string request = trim(pending);
            pending.clear();
            if (!request.empty() && request.back() == ';') request.pop_back();
            request = trim(request);

            sendAll(sock, request + "\n");
            std::string response = readResponse(sock);
            std::cout << response;
            if (!response.empty() && response.back() != '\n') std::cout << '\n';

            std::string token;
            if (startsWithTokenLine(response, token)) {
                sendAll(sock, "AUTH " + token + "\n");
                std::string authResp = readResponse(sock);
                std::cout << authResp;
                if (!authResp.empty() && authResp.back() != '\n') std::cout << '\n';
            }
        }

        close(sock);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Client error: " << e.what() << "\n";
        return 1;
    }
}
