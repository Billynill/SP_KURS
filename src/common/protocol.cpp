#include "common/protocol.hpp"

#include "common/json_util.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <sstream>

namespace sp::common {

namespace {

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string extract_json_string(const std::string& json, const std::string& key) {
    const std::string pat = "\"" + key + "\"";
    const auto pos = json.find(pat);
    if (pos == std::string::npos) {
        return {};
    }
    auto i = json.find(':', pos + pat.size());
    if (i == std::string::npos) {
        return {};
    }
    ++i;
    while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) {
        ++i;
    }
    if (i >= json.size() || json[i] != '"') {
        return {};
    }
    ++i;
    std::ostringstream val;
    while (i < json.size()) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            val << json[i + 1];
            i += 2;
            continue;
        }
        if (json[i] == '"') {
            break;
        }
        val << json[i++];
    }
    return val.str();
}

bool extract_json_bool(const std::string& json, const std::string& key, bool def) {
    const std::string pat = "\"" + key + "\"";
    const auto pos = json.find(pat);
    if (pos == std::string::npos) {
        return def;
    }
    auto i = json.find(':', pos + pat.size());
    if (i == std::string::npos) {
        return def;
    }
    const auto tail = json.substr(i + 1, 8);
    if (tail.find("true") != std::string::npos) {
        return true;
    }
    if (tail.find("false") != std::string::npos) {
        return false;
    }
    return def;
}

}  // namespace

Request parse_request_json(const std::string& json) {
    Request req;
    const std::string type = to_lower(extract_json_string(json, "type"));
    if (type == "status") {
        req.type = MessageType::Status;
    } else if (type == "ping") {
        req.type = MessageType::Ping;
    } else if (type == "metrics") {
        req.type = MessageType::Metrics;
    } else {
        req.type = MessageType::Query;
    }
    req.client_id = extract_json_string(json, "client_id");
    req.handler_id = extract_json_string(json, "handler_id");
    req.body = extract_json_string(json, "body");
    if (req.body.empty()) {
        req.body = extract_json_string(json, "job_id");
    }
    req.prefer_async = extract_json_bool(json, "async", false);
    return req;
}

Response parse_response_json(const std::string& json) {
    Response resp;
    resp.ok = json.find(R"("ok":true)") != std::string::npos;
    resp.async = json.find(R"("async":true)") != std::string::npos;
    resp.job_id = extract_json_string(json, "job_id");
    resp.error = extract_json_string(json, "error");
    const auto data_pos = json.find(R"("data":)");
    if (data_pos != std::string::npos) {
        auto i = data_pos + 7;
        while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) {
            ++i;
        }
        if (i < json.size() && json[i] == '"') {
            ++i;
            while (i < json.size()) {
                if (json[i] == '\\' && i + 1 < json.size()) {
                    resp.data.push_back(json[i + 1]);
                    i += 2;
                    continue;
                }
                if (json[i] == '"') {
                    break;
                }
                resp.data.push_back(json[i++]);
            }
        } else {
            size_t end = json.size() - 1;
            while (end > i && json[end] != '}') {
                --end;
            }
            resp.data = json.substr(i, end - i);
        }
    }
    const auto sc = json.find(R"("status_code":)");
    if (sc != std::string::npos) {
        resp.status_code = std::stoi(json.substr(sc + 14));
    } else {
        resp.status_code = resp.ok ? 200 : 500;
    }
    return resp;
}

std::string serialize_response(const Response& resp) {
    std::ostringstream oss;
    oss << R"({"ok":)" << (resp.ok ? "true" : "false");
    if (resp.async) {
        oss << R"(,"async":true,"job_id":")" << json_escape(resp.job_id) << '"';
    }
    if (!resp.data.empty()) {
        if (resp.data.front() == '[' || resp.data.front() == '{') {
            oss << R"(,"data":)" << resp.data;
        } else {
            oss << R"(,"data":")" << json_escape(resp.data) << '"';
        }
    }
    if (!resp.error.empty()) {
        oss << R"(,"error":")" << json_escape(resp.error) << '"';
    }
    oss << R"(,"status_code":)" << resp.status_code << '}';
    return oss.str();
}

std::optional<std::string> extract_shard_key(const std::string& sql) {
    static const std::regex use_re(R"(\bUSE\s+([A-Za-z_][A-Za-z0-9_]*)\b)",
                                   std::regex::icase);
    static const std::regex create_db_re(
        R"(\bCREATE\s+DATABASE\s+([A-Za-z_][A-Za-z0-9_]*)\b)", std::regex::icase);
    static const std::regex drop_db_re(R"(\bDROP\s+DATABASE\s+([A-Za-z_][A-Za-z0-9_]*)\b)",
                                       std::regex::icase);
    static const std::regex qualified_re(
        R"(\b(?:FROM|INTO|UPDATE|TABLE)\s+([A-Za-z_][A-Za-z0-9_]*)\.[A-Za-z_][A-Za-z0-9_]*)",
        std::regex::icase);

    std::smatch m;
    if (std::regex_search(sql, m, use_re) && m.size() > 1) {
        return m[1].str();
    }
    if (std::regex_search(sql, m, create_db_re) && m.size() > 1) {
        return m[1].str();
    }
    if (std::regex_search(sql, m, drop_db_re) && m.size() > 1) {
        return m[1].str();
    }
    if (std::regex_search(sql, m, qualified_re) && m.size() > 1) {
        return m[1].str();
    }
    return std::nullopt;
}

bool is_long_running_query(const std::string& sql) {
    const std::string s = to_lower(sql);
    if (s.find("create database") != std::string::npos) {
        return true;
    }
    if (s.find("drop database") != std::string::npos) {
        return true;
    }
    if (s.find("create table") != std::string::npos) {
        return true;
    }
    if (s.find("drop table") != std::string::npos) {
        return true;
    }
    // Multiple VALUE tuples in INSERT.
    size_t count = 0;
    size_t pos = 0;
    while ((pos = s.find("value", pos)) != std::string::npos) {
        ++count;
        ++pos;
        if (count >= 2) {
            return true;
        }
    }
    return false;
}

}  // namespace sp::common
