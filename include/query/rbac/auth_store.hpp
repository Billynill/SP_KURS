#pragma once

#include "query/ast.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sp::query::rbac {

struct UserRecord {
    std::string salt;
    std::string password_hash;
    std::unordered_set<std::string> groups;
};

struct DbPermissions {
    bool read = false;
    bool write = false;
    bool create_table = false;
    bool drop_table = false;
    bool drop_database = false;
};

struct PermissionContext {
    std::string database;
    std::optional<std::string> table;
    PermissionKind kind = PermissionKind::Read;
};

class AuthStore {
public:
    explicit AuthStore(std::filesystem::path path);

    bool empty() const { return users_.empty(); }
    bool user_exists(const std::string& name) const;
    bool create_user(const std::string& name, const std::string& password, std::string& error);
    bool create_group(const std::string& name, std::string& error);
    bool add_user_to_group(const std::string& user, const std::string& group, std::string& error);
    bool authenticate(const std::string& user, const std::string& password, std::string& error) const;

    bool grant(PermissionKind perm, const std::string& database,
               const std::optional<std::string>& table, const GrantTarget& target,
               std::string& error);
    bool revoke(PermissionKind perm, const std::string& database,
                const std::optional<std::string>& table, const GrantTarget& target,
                std::string& error);
    bool set_default(PermissionKind perm, const std::string& database,
                     const std::optional<std::string>& table, const GrantTarget& target,
                     std::string& error);

    bool check(const std::string& username, const PermissionContext& ctx) const;

    bool persist(std::string& error);

private:
    std::filesystem::path path_;
    std::unordered_map<std::string, UserRecord> users_;
    std::unordered_set<std::string> groups_;
    // key: db or db.table, value: map target -> permissions
    std::unordered_map<std::string, std::unordered_map<std::string, DbPermissions>> grants_;
    std::unordered_map<std::string, std::unordered_map<std::string, DbPermissions>> defaults_;

    static std::string target_key(const GrantTarget& t);
    static void apply_perm(DbPermissions& p, PermissionKind kind, bool allow);
    static bool has_perm(const DbPermissions& p, PermissionKind kind);
    bool load();
};

}  // namespace sp::query::rbac
