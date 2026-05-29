#pragma once

#include <filesystem>
#include <string>

namespace sp::client {

class DbmsClient {
public:
    explicit DbmsClient(std::string host, uint16_t port, std::string client_id);

    // Execute SQL (or STATUS <guid>). Returns response body printed for user.
    bool execute_line(const std::string& line, std::string& output, int& status_code);

    bool show_metrics(std::string& output);

private:
    std::string host_;
    uint16_t port_;
    std::string client_id_;

    bool send_request(const std::string& json, std::string& response_json);
    static std::string build_query_request(const std::string& client_id, const std::string& body,
                                           bool async);
};

}  // namespace sp::client
