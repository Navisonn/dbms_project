// AuthManager.cpp
#include "auth/AuthManager.h"
#include "utils/ManualString.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include "utils/ManualCrypto.h"

AuthManager& AuthManager::instance() {
    static AuthManager am;
    return am;
}

AuthManager::AuthManager() {
    loadUsers();
}

std::string generateSalt(const std::string& username) {
    return ManualCrypto::makeSalt(username);
}

bool AuthManager::registerUser(const std::string& username, const std::string& password) {
    if (username.empty() || password.empty()) return false;
    if (users.count(username)) return false;
    
    User u;
    u.username = username;
    u.salt = generateSalt(username);
    u.passwordHash = simpleHash(password + u.salt);
    users[username] = u;
    saveUsers();
    return true;
}

std::string AuthManager::login(const std::string& username, const std::string& password) {
    if (!users.count(username)) return "";
    
    User& u = users[username];
    std::string hash = simpleHash(password + u.salt);
    
    if (hash != u.passwordHash) return "";
    
    return createToken(username, u.salt);
}

bool AuthManager::createGroup(const std::string& groupName) {
    if (groupName.empty() || groups.count(groupName)) return false;
    Group g;
    g.name = groupName;
    groups[groupName] = g;
    saveUsers();
    return true;
}

bool AuthManager::addUserToGroup(const std::string& username, const std::string& groupName) {
    if (!users.count(username) || !groups.count(groupName)) return false;
    users[username].groups.insert(groupName);
    saveUsers();
    return true;
}

bool AuthManager::hasUser(const std::string& username) const {
    return users.count(username) != 0;
}

bool AuthManager::hasGroup(const std::string& groupName) const {
    return groups.count(groupName) != 0;
}

bool AuthManager::hasPermission(const std::string& username, const std::string& dbName, Permission perm) {
    if (!users.count(username)) return false;
    const User& u = users[username];
    
    int rights = 0;

    // 1) права по умолчанию для БД
    if (defaultRights.count(dbName)) rights |= defaultRights[dbName];

    // 2) персональные права пользователя
    if (u.dbPermissions.count(dbName)) rights |= u.dbPermissions.at(dbName);

    // 3) права всех групп, в которых состоит пользователь
    for (const auto& groupName : u.groups) {
        auto git = groups.find(groupName);
        if (git == groups.end()) continue;
        auto pit = git->second.dbPermissions.find(dbName);
        if (pit != git->second.dbPermissions.end()) rights |= pit->second;
    }
    
    return (rights & static_cast<int>(perm)) != 0;
}

void AuthManager::grant(const std::string& username, const std::string& dbName, int perms) {
    if (!users.count(username)) return;
    users[username].dbPermissions[dbName] |= perms;
    saveUsers();
}

void AuthManager::grantGroup(const std::string& groupName, const std::string& dbName, int perms) {
    if (!groups.count(groupName)) return;
    groups[groupName].dbPermissions[dbName] |= perms;
    saveUsers();
}

void AuthManager::setDefaultRights(const std::string& dbName, int perms) {
    defaultRights[dbName] = perms;
    saveUsers();
}

bool AuthManager::isLoggedIn(const std::string& token) {
    return !verifyToken(token).empty();
}

std::string AuthManager::getUsername(const std::string& token) {
    return verifyToken(token);
}

void AuthManager::saveUsers() {
    std::ofstream f(usersFile);
    if (!f.is_open()) return;

    f << "AUTH_V2\n";

    f << users.size() << "\n";
    for (const auto& [name, u] : users) {
        (void)name;
        f << u.username << "\n" << u.passwordHash << "\n" << u.salt << "\n";

        f << u.dbPermissions.size() << "\n";
        for (const auto& [db, perm] : u.dbPermissions) {
            f << db << " " << perm << "\n";
        }

        f << u.groups.size() << "\n";
        for (const auto& groupName : u.groups) {
            f << groupName << "\n";
        }
    }

    f << groups.size() << "\n";
    for (const auto& [name, g] : groups) {
        (void)name;
        f << g.name << "\n";
        f << g.dbPermissions.size() << "\n";
        for (const auto& [db, perm] : g.dbPermissions) {
            f << db << " " << perm << "\n";
        }
    }

    f << defaultRights.size() << "\n";
    for (const auto& [db, perm] : defaultRights) {
        f << db << " " << perm << "\n";
    }
}

void AuthManager::loadUsersLegacy(std::ifstream& f, size_t userCount) {
    users.clear();
    groups.clear();
    defaultRights.clear();

    for (size_t i = 0; i < userCount; i++) {
        User u;
        std::getline(f, u.username);
        std::getline(f, u.passwordHash);
        std::getline(f, u.salt);

        size_t permCount = 0;
        f >> permCount;
        f.ignore();
        for (size_t j = 0; j < permCount; j++) {
            std::string db;
            int perm;
            f >> db >> perm;
            f.ignore();
            u.dbPermissions[db] = perm;
        }
        users[u.username] = u;
    }

    size_t defCount = 0;
    if (f >> defCount) {
        f.ignore();
        for (size_t i = 0; i < defCount; i++) {
            std::string db;
            int perm;
            f >> db >> perm;
            f.ignore();
            defaultRights[db] = perm;
        }
    }
}

void AuthManager::loadUsers() {
    std::ifstream f(usersFile);
    if (!f.is_open()) return;

    std::string firstLine;
    std::getline(f, firstLine);

    if (firstLine != "AUTH_V2") {
        // Совместимость со старым users.dat, где первой строкой было число пользователей.
        size_t userCount = 0;
        try {
            unsigned long long parsedCount = 0;
            ManualString::parseUnsignedLongLong(firstLine, parsedCount);
            userCount = static_cast<size_t>(parsedCount);
        } catch (...) {
            return;
        }
        loadUsersLegacy(f, userCount);
        return;
    }

    users.clear();
    groups.clear();
    defaultRights.clear();

    size_t userCount = 0;
    f >> userCount;
    f.ignore();
    for (size_t i = 0; i < userCount; i++) {
        User u;
        std::getline(f, u.username);
        std::getline(f, u.passwordHash);
        std::getline(f, u.salt);

        size_t permCount = 0;
        f >> permCount;
        f.ignore();
        for (size_t j = 0; j < permCount; j++) {
            std::string db;
            int perm;
            f >> db >> perm;
            f.ignore();
            u.dbPermissions[db] = perm;
        }

        size_t groupCount = 0;
        f >> groupCount;
        f.ignore();
        for (size_t j = 0; j < groupCount; j++) {
            std::string groupName;
            std::getline(f, groupName);
            if (!groupName.empty()) u.groups.insert(groupName);
        }

        users[u.username] = u;
    }

    size_t groupCount = 0;
    f >> groupCount;
    f.ignore();
    for (size_t i = 0; i < groupCount; i++) {
        Group g;
        std::getline(f, g.name);

        size_t permCount = 0;
        f >> permCount;
        f.ignore();
        for (size_t j = 0; j < permCount; j++) {
            std::string db;
            int perm;
            f >> db >> perm;
            f.ignore();
            g.dbPermissions[db] = perm;
        }
        groups[g.name] = g;
    }

    size_t defCount = 0;
    if (f >> defCount) {
        f.ignore();
        for (size_t i = 0; i < defCount; i++) {
            std::string db;
            int perm;
            f >> db >> perm;
            f.ignore();
            defaultRights[db] = perm;
        }
    }
}
