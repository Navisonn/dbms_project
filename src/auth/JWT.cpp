// JWT.cpp
#include "auth/JWT.h"
#include "utils/ManualCrypto.h"

std::string simpleHash(const std::string& input) {
    return ManualCrypto::hashString(input);
}


std::string createToken(const std::string& username, const std::string& salt) {
    // Простой токен: base64(username:salt:hash)
    std::string data = username + ":" + salt + ":" + simpleHash(username + salt);
    std::string encoded;
    static const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < data.size(); i += 3) {
        int val = 0;
        int count = 0;
        for (int j = 0; j < 3 && i + j < data.size(); j++) {
            val = (val << 8) | (unsigned char)data[i + j];
            count++;
        }
        val <<= (3 - count) * 8;
        for (int j = 0; j <= count; j++) {
            encoded += chars[(val >> (18 - j * 6)) & 0x3F];
        }
        for (int j = count; j < 2; j++) encoded += '=';
    }
    return encoded;
}

std::string verifyToken(const std::string& token) {
    // Декодируем и проверяем формат username:salt:hash
    std::string decoded;
    static const int decodeTable[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1
    };
    
    for (size_t i = 0; i < token.size(); i += 4) {
        int vals[4] = {0,0,0,0};
        int count = 0;
        for (int j = 0; j < 4 && i + j < token.size(); j++) {
            if (token[i + j] == '=') break;
            vals[j] = decodeTable[(unsigned char)token[i + j]];
            count++;
        }
        int val = (vals[0] << 18) | (vals[1] << 12) | (vals[2] << 6) | vals[3];
        for (int j = 0; j < count - 1; j++) {
            decoded += (char)((val >> (16 - j * 8)) & 0xFF);
        }
    }
    
    size_t pos1 = decoded.find(':');
    size_t pos2 = decoded.find(':', pos1 + 1);
    if (pos1 == std::string::npos || pos2 == std::string::npos) return "";
    
    std::string username = decoded.substr(0, pos1);
    std::string salt = decoded.substr(pos1 + 1, pos2 - pos1 - 1);
    std::string hash = decoded.substr(pos2 + 1);
    
    if (hash != simpleHash(username + salt)) return "";
    return username;
}