// AuthManager.h
#pragma once
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <fstream>
#include <sstream>
#include "auth/JWT.h"

enum class Permission {
    NONE = 0,
    READ = 1,
    WRITE = 2,
    CREATE_TABLE = 4,
    DROP_TABLE = 8,
    DROP_DB = 16,
    ALL = 31
};

struct User {
    std::string username;
    std::string passwordHash;
    std::string salt;
    std::unordered_map<std::string, int> dbPermissions; // db_name -> Permission bits
    std::unordered_set<std::string> groups;             // group names
};

struct Group {
    std::string name;
    std::unordered_map<std::string, int> dbPermissions; // db_name -> Permission bits
};

class AuthManager {
public:
    static AuthManager& instance();
    
    bool registerUser(const std::string& username, const std::string& password);
    std::string login(const std::string& username, const std::string& password);

    bool createGroup(const std::string& groupName);
    bool addUserToGroup(const std::string& username, const std::string& groupName);
    bool hasUser(const std::string& username) const;
    bool hasGroup(const std::string& groupName) const;

    bool hasPermission(const std::string& username, const std::string& dbName, Permission perm);
    void grant(const std::string& username, const std::string& dbName, int perms);          // grant to user
    void grantGroup(const std::string& groupName, const std::string& dbName, int perms);    // grant to group
    void setDefaultRights(const std::string& dbName, int perms);

    bool isLoggedIn(const std::string& token);
    std::string getUsername(const std::string& token);
    
private:
    AuthManager();
    void saveUsers();
    void loadUsers();
    void loadUsersLegacy(std::ifstream& f, size_t userCount);
    
    std::unordered_map<std::string, User> users;
    std::unordered_map<std::string, Group> groups;
    std::unordered_map<std::string, int> defaultRights;
    std::string secretKey = "my-secret-key-2026";
    std::string usersFile = "users.dat";
};
