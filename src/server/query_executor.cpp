#include "server/query_executor.hpp"

#include "common/json_util.hpp"
#include "storage/system_catalog.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace sp::server {

namespace {

std::string trim(std::string s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    while (!s.empty() && s.back() == ';') {
        s.pop_back();
    }
    return s;
}

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

}  // namespace

StorageQueryExecutor::StorageQueryExecutor(std::string data_root)
    : data_root_(std::move(data_root)) {}

std::string StorageQueryExecutor::execute(const std::string& sql) {
    const std::string q = upper(trim(sql));
    if (q.empty()) {
        return sp::common::json_error("empty query");
    }
    if (q == "PING") {
        return R"({"ok":true,"data":"PONG"})";
    }

    sp::storage::SystemCatalog catalog(data_root_);

    if (q.rfind("CREATE DATABASE ", 0) == 0) {
        const std::string name = trim(sql.substr(16));
        const auto r = catalog.create_database(name);
        if (!sp::storage::is_ok(r)) {
            return sp::common::json_error(sp::storage::error_message(r));
        }
        if (auto pr = catalog.persist(); !sp::storage::is_ok(pr)) {
            return sp::common::json_error(sp::storage::error_message(pr));
        }
        return R"({"ok":true,"data":"created"})";
    }
    if (q.rfind("DROP DATABASE ", 0) == 0) {
        const std::string name = trim(sql.substr(14));
        const auto r = catalog.drop_database(name);
        if (!sp::storage::is_ok(r)) {
            return sp::common::json_error(sp::storage::error_message(r));
        }
        if (auto pr = catalog.persist(); !sp::storage::is_ok(pr)) {
            return sp::common::json_error(sp::storage::error_message(pr));
        }
        return R"({"ok":true,"data":"dropped"})";
    }
    if (q.rfind("USE ", 0) == 0) {
        const std::string name = trim(sql.substr(4));
        const auto r = catalog.use_database(name);
        if (!sp::storage::is_ok(r)) {
            return sp::common::json_error(sp::storage::error_message(r));
        }
        return R"({"ok":true,"data":"ok"})";
    }

    return sp::common::json_error(
        "SQL executor not fully integrated on this node; storage admin commands: PING, CREATE "
        "DATABASE, DROP DATABASE, USE");
}

}  // namespace sp::server
