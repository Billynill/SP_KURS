#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace sp::common {

enum class MessageType { Query, Status, Ping, Metrics };

struct Request {
    MessageType type{MessageType::Query};
    std::string client_id;
    std::string handler_id;
    std::string body;       // SQL text or job id
    bool prefer_async{false};
};

struct Response {
    bool ok{false};
    bool async{false};
    std::string job_id;
    std::string data;   // JSON array payload or plain text
    std::string error;
    int status_code{500};
};

Request parse_request_json(const std::string& json);
Response parse_response_json(const std::string& json);
std::string serialize_response(const Response& resp);

// Extract database name for sharding (USE db / CREATE DATABASE db / db.table).
std::optional<std::string> extract_shard_key(const std::string& sql);

bool is_long_running_query(const std::string& sql);

}  // namespace sp::common
