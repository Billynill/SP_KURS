#include "client/dbms_client.hpp"

#include "common/json_util.hpp"
#include "common/protocol.hpp"
#include "net/socket.hpp"

#include <sstream>

namespace sp::client {

DbmsClient::DbmsClient(std::string host, uint16_t port, std::string client_id)
    : host_(std::move(host)), port_(port), client_id_(std::move(client_id)) {}

std::string DbmsClient::build_query_request(const std::string& client_id, const std::string& body,
                                            bool async) {
    std::ostringstream oss;
    oss << R"({"type":"query","client_id":")" << sp::common::json_escape(client_id)
        << R"(","handler_id":"client","body":")" << sp::common::json_escape(body) << '"';
    if (async) {
        oss << R"(,"async":true)";
    }
    oss << '}';
    return oss.str();
}

bool DbmsClient::send_request(const std::string& json, std::string& response_json) {
    const int fd = sp::net::connect_tcp(host_, port_);
    if (fd < 0) {
        return false;
    }
    const bool ok = sp::net::send_json(fd, json);
    const auto resp = ok ? sp::net::recv_json(fd) : std::nullopt;
    sp::net::close_socket(fd);
    if (!resp) {
        return false;
    }
    response_json = *resp;
    return true;
}

bool DbmsClient::execute_line(const std::string& line, std::string& output, int& status_code) {
    std::string body = line;
    bool async = false;
    std::string req_json;

    if (body.rfind("GET_STATUS ", 0) == 0 || body.rfind("get_status ", 0) == 0) {
        const std::string job = body.substr(body.find(' ') + 1);
        std::ostringstream oss;
        oss << R"({"type":"status","client_id":")" << sp::common::json_escape(client_id_)
            << R"(","handler_id":"client","body":")" << sp::common::json_escape(job) << "\"}";
        req_json = oss.str();
    } else if (body.rfind("METRICS", 0) == 0) {
        return show_metrics(output);
    } else {
        async = sp::common::is_long_running_query(body);
        req_json = build_query_request(client_id_, body, async);
    }

    std::string resp;
    if (!send_request(req_json, resp)) {
        output = sp::common::json_error("connection to entrypoint failed");
        status_code = 503;
        return false;
    }

    output = resp;
    status_code = 200;
    if (resp.find(R"("ok":false)") != std::string::npos) {
        status_code = 400;
        return false;
    }
  // Async accepted — print job id hint.
    if (resp.find(R"("async":true)") != std::string::npos) {
        status_code = 202;
    }
    return true;
}

bool DbmsClient::show_metrics(std::string& output) {
    std::ostringstream oss;
    oss << R"({"type":"metrics","client_id":")" << sp::common::json_escape(client_id_)
        << R"(","handler_id":"client","body":""})";
    return send_request(oss.str(), output);
}

}  // namespace sp::client
