#include "query/rbac/auth_store.hpp"

#include "query/rbac/crypto.hpp"

#include <fstream>
#include <sstream>

namespace sp::query::rbac {
namespace {

std::string scope_key(const std::string& db, const std::optional<std::string>& table) {
    if (table) return db + "." + *table;
    return db;
}

}  // namespace

AuthStore::AuthStore(std::filesystem::path path) : path_(std::move(path)) { load(); }

bool AuthStore::user_exists(const std::string& name) const {
    return users_.find(name) != users_.end();
}

bool AuthStore::create_user(const std::string& name, const std::string& password, std::string& error) {
    if (name.empty()) {
        error = "empty username";
        return false;
    }
    if (users_.count(name)) {
        error = "user already exists";
        return false;
    }
    UserRecord rec;
    rec.salt = random_salt();
    rec.password_hash = hash_password(password, rec.salt);
    users_[name] = std::move(rec);
    return true;
}

bool AuthStore::create_group(const std::string& name, std::string& error) {
    if (groups_.count(name)) {
        error = "group already exists";
        return false;
    }
    groups_.insert(name);
    return true;
}

bool AuthStore::add_user_to_group(const std::string& user, const std::string& group,
                                  std::string& error) {
    auto it = users_.find(user);
    if (it == users_.end()) {
        error = "unknown user";
        return false;
    }
    if (!groups_.count(group)) {
        error = "unknown group";
        return false;
    }
    it->second.groups.insert(group);
    return true;
}

bool AuthStore::authenticate(const std::string& user, const std::string& password,
                             std::string& error) const {
    const auto it = users_.find(user);
    if (it == users_.end()) {
        error = "invalid credentials";
        return false;
    }
    if (!verify_password(password, it->second.salt, it->second.password_hash)) {
        error = "invalid credentials";
        return false;
    }
    return true;
}

std::string AuthStore::target_key(const GrantTarget& t) {
    return (t.is_group ? "G:" : "U:") + t.name;
}

void AuthStore::apply_perm(DbPermissions& p, PermissionKind kind, bool allow) {
    if (!allow) return;
    switch (kind) {
        case PermissionKind::Read: p.read = true; break;
        case PermissionKind::Write: p.write = true; break;
        case PermissionKind::CreateTable: p.create_table = true; break;
        case PermissionKind::DropTable: p.drop_table = true; break;
        case PermissionKind::DropDatabase: p.drop_database = true; break;
    }
}

bool AuthStore::has_perm(const DbPermissions& p, PermissionKind kind) {
    switch (kind) {
        case PermissionKind::Read: return p.read;
        case PermissionKind::Write: return p.write;
        case PermissionKind::CreateTable: return p.create_table;
        case PermissionKind::DropTable: return p.drop_table;
        case PermissionKind::DropDatabase: return p.drop_database;
    }
    return false;
}

bool AuthStore::grant(PermissionKind perm, const std::string& database,
                      const std::optional<std::string>& table, const GrantTarget& target,
                      std::string& error) {
    (void)error;
    if (target.is_group && !groups_.count(target.name)) {
        error = "unknown group";
        return false;
    }
    if (!target.is_group && !users_.count(target.name)) {
        error = "unknown user";
        return false;
    }
    auto& slot = grants_[scope_key(database, table)][target_key(target)];
    DbPermissions merged = slot;
    apply_perm(merged, perm, true);
    slot = merged;
    return true;
}

bool AuthStore::revoke(PermissionKind perm, const std::string& database,
                       const std::optional<std::string>& table, const GrantTarget& target,
                       std::string& error) {
    (void)error;
    const auto sk = scope_key(database, table);
    auto git = grants_.find(sk);
    if (git == grants_.end()) return true;
    auto tit = git->second.find(target_key(target));
    if (tit == git->second.end()) return true;
    DbPermissions p = tit->second;
    switch (perm) {
        case PermissionKind::Read: p.read = false; break;
        case PermissionKind::Write: p.write = false; break;
        case PermissionKind::CreateTable: p.create_table = false; break;
        case PermissionKind::DropTable: p.drop_table = false; break;
        case PermissionKind::DropDatabase: p.drop_database = false; break;
    }
    tit->second = p;
    return true;
}

bool AuthStore::set_default(PermissionKind perm, const std::string& database,
                            const std::optional<std::string>& table, const GrantTarget& target,
                            std::string& error) {
    if (target.is_group && !groups_.count(target.name)) {
        error = "unknown group";
        return false;
    }
    if (!target.is_group && !users_.count(target.name)) {
        error = "unknown user";
        return false;
    }
    auto& slot = defaults_[scope_key(database, table)][target_key(target)];
    DbPermissions merged = slot;
    apply_perm(merged, perm, true);
    slot = merged;
    return true;
}

bool AuthStore::check(const std::string& username, const PermissionContext& ctx) const {
    const auto user_it = users_.find(username);
    if (user_it == users_.end()) return false;

    auto check_in = [&](const std::unordered_map<std::string, std::unordered_map<std::string, DbPermissions>>& map,
                        const std::string& scope) {
        const auto git = map.find(scope);
        if (git == map.end()) return false;
        const std::string uk = "U:" + username;
        if (const auto uit = git->second.find(uk); uit != git->second.end()) {
            if (has_perm(uit->second, ctx.kind)) return true;
        }
        for (const auto& g : user_it->second.groups) {
            const std::string gk = "G:" + g;
            if (const auto gt = git->second.find(gk); gt != git->second.end()) {
                if (has_perm(gt->second, ctx.kind)) return true;
            }
        }
        return false;
    };

    auto check_scope = [&](const std::string& scope) {
        if (check_in(grants_, scope)) return true;
        return check_in(defaults_, scope);
    };

    if (ctx.table) {
        if (check_scope(scope_key(ctx.database, ctx.table))) return true;
    }
    return check_scope(scope_key(ctx.database, std::nullopt));
}

bool AuthStore::load() {
    users_.clear();
    groups_.clear();
    grants_.clear();
    defaults_.clear();
    std::ifstream in(path_);
    if (!in) return true;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string tag;
        iss >> tag;
        if (tag == "USER") {
            UserRecord rec;
            std::string name;
            iss >> name >> rec.salt >> rec.password_hash;
            users_[name] = std::move(rec);
        } else if (tag == "GROUP") {
            std::string g;
            iss >> g;
            groups_.insert(g);
        } else if (tag == "MEMBER") {
            std::string u, g;
            iss >> u >> g;
            users_[u].groups.insert(g);
        } else if (tag == "GRANT" || tag == "DEFAULT") {
            std::string scope, target, perm;
            iss >> scope >> target >> perm;
            DbPermissions p{};
            if (perm == "READ") p.read = true;
            else if (perm == "WRITE") p.write = true;
            else if (perm == "CREATE_TABLE") p.create_table = true;
            else if (perm == "DROP_TABLE") p.drop_table = true;
            else if (perm == "DROP_DATABASE") p.drop_database = true;
            auto& map = tag == "DEFAULT" ? defaults_ : grants_;
            auto& slot = map[scope][target];
            slot.read = slot.read || p.read;
            slot.write = slot.write || p.write;
            slot.create_table = slot.create_table || p.create_table;
            slot.drop_table = slot.drop_table || p.drop_table;
            slot.drop_database = slot.drop_database || p.drop_database;
        }
    }
    return true;
}

bool AuthStore::persist(std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(path_.parent_path(), ec);
    std::ofstream out(path_);
    if (!out) {
        error = "cannot write auth store";
        return false;
    }
    for (const auto& [name, rec] : users_) {
        out << "USER " << name << ' ' << rec.salt << ' ' << rec.password_hash << '\n';
    }
    for (const auto& g : groups_) out << "GROUP " << g << '\n';
    for (const auto& [name, rec] : users_) {
        for (const auto& g : rec.groups) out << "MEMBER " << name << ' ' << g << '\n';
    }
    auto write_perms = [&](const char* tag,
                           const std::unordered_map<std::string,
                                                    std::unordered_map<std::string, DbPermissions>>& map) {
        for (const auto& [scope, targets] : map) {
            for (const auto& [target, perms] : targets) {
                if (perms.read) out << tag << ' ' << scope << ' ' << target << " READ\n";
                if (perms.write) out << tag << ' ' << scope << ' ' << target << " WRITE\n";
                if (perms.create_table)
                    out << tag << ' ' << scope << ' ' << target << " CREATE_TABLE\n";
                if (perms.drop_table) out << tag << ' ' << scope << ' ' << target << " DROP_TABLE\n";
                if (perms.drop_database)
                    out << tag << ' ' << scope << ' ' << target << " DROP_DATABASE\n";
            }
        }
    };
    write_perms("GRANT", grants_);
    write_perms("DEFAULT", defaults_);
    return true;
}

}  // namespace sp::query::rbac
