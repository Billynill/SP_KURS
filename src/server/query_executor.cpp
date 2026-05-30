#include "server/query_executor.hpp"

#include "common/json_util.hpp"
#include "query/engine.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace sp::server {
namespace {

constexpr const char* kJwtSecret = "sp-dbms-cluster-secret-change-in-production";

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

std::string execution_to_json(const sp::query::ExecutionResult& r) {
    if (!r.ok) {
        return sp::common::json_error(r.error);
    }
    if (r.output.empty()) {
        return R"({"ok":true})";
    }
    const char first = r.output.front();
    if (first == '[' || first == '{') {
        return R"({"ok":true,"data":)" + r.output + '}';
    }
    return sp::common::json_ok_string(r.output);
}

}  // namespace

StorageQueryExecutor::StorageQueryExecutor(std::string data_root)
    : data_root_(std::move(data_root)),
      engine_(std::filesystem::path(data_root_), kJwtSecret) {}

std::string StorageQueryExecutor::execute(const std::string& sql) {
    const std::string q = upper(trim(sql));
    if (q.empty()) {
        return sp::common::json_error("empty query");
    }
    if (q == "PING") {
        return R"({"ok":true,"data":"PONG"})";
    }
    return execution_to_json(engine_.execute_line(sql));
}

}  // namespace sp::server
