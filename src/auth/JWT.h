// JWT.h
#pragma once
#include <string>
#include <map>

std::string simpleHash(const std::string& input);
std::string createToken(const std::string& username, const std::string& salt);
std::string verifyToken(const std::string& token);