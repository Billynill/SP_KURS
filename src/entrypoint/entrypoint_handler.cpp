#include "entrypoint/entrypoint_handler.hpp"

#include "common/json_util.hpp"
#include "common/protocol.hpp"
#include "net/socket.hpp"

#include <sstream>

namespace sp::entrypoint {

EntrypointHandler::EntrypointHandler(ShardRouter* router, std::filesystem::path access_log_path)
    : router_(router), access_log_(std::move(access_log_path)) {}

sp::common::Response EntrypointHandler::forward_to_storage(const StorageNode& node,
                                                           const sp::common::Request& req) {
    const int fd = sp::net::connect_tcp(node.host, node.port);
    if (fd < 0) {
        sp::common::Response r;
        r.ok = false;
        r.error = "storage node unreachable: " + node.id;
        r.status_code = 503;
        return r;
    }

    std::ostringstream req_json;
    req_json << R"({"type":")";
    switch (req.type) {
        case sp::common::MessageType::Status:
            req_json << "status";
            break;
        case sp::common::MessageType::Ping:
            req_json << "ping";
            break;
        case sp::common::MessageType::Metrics:
            req_json << "metrics";
            break;
        default:
            req_json << "query";
            break;
    }
    req_json << R"(","client_id":")" << sp::common::json_escape(req.client_id)
             << R"(","handler_id":")" << sp::common::json_escape(node.id) << R"(","body":")"
             << sp::common::json_escape(req.body) << R"(")";
    if (req.prefer_async) {
        req_json << R"(,"async":true)";
    }
    req_json << '}';

    sp::common::Response out;
    if (!sp::net::send_json(fd, req_json.str())) {
        out.ok = false;
        out.error = "failed to send to storage";
        out.status_code = 502;
        sp::net::close_socket(fd);
        return out;
    }
    const auto resp_json = sp::net::recv_json(fd);
    sp::net::close_socket(fd);
    if (!resp_json) {
        out.ok = false;
        out.error = "no response from storage";
        out.status_code = 502;
        return out;
    }

    out = sp::common::parse_response_json(*resp_json);
    return out;
}

sp::common::Response EntrypointHandler::handle(const sp::common::Request& req) {
    const auto started_sys = std::chrono::system_clock::now();
    const auto started = std::chrono::steady_clock::now();

    sp::common::Response resp;
    std::string handler_id = "entrypoint";

    auto finish = [&](bool ok, int code) {
        resp.ok = ok;
        resp.status_code = code;
        const auto ended = std::chrono::steady_clock::now();
        metrics_.record_request(started, ended, !ok);
        sp::logging::AccessRecord rec;
        rec.request_body = req.body;
        rec.client_id = req.client_id;
        rec.handler_id = handler_id;
        rec.started = started_sys;
        rec.finished = std::chrono::system_clock::now();
        rec.status_code = code;
        access_log_.write(rec);
    };

    if (req.type == sp::common::MessageType::Metrics) {
        // Aggregate metrics from all alive storage nodes (decentralized collection view).
        std::ostringstream agg;
        agg << R"({"nodes":[)";
        bool first = true;
        for (const auto& node : router_->alive_nodes()) {
            sp::common::Request mreq = req;
            mreq.type = sp::common::MessageType::Metrics;
            const auto node_resp = forward_to_storage(node, mreq);
            if (!first) {
                agg << ',';
            }
            first = false;
            agg << R"({"id":")" << sp::common::json_escape(node.id) << R"(","metrics":)"
                << (node_resp.data.empty() ? "{}" : node_resp.data) << '}';
        }
        agg << R"(],"entrypoint":)" << metrics_.to_json() << '}';
        resp.data = agg.str();
        finish(true, 200);
        return resp;
    }

    if (req.type == sp::common::MessageType::Status) {
        // Status requests may hit any node that accepted the job; try all alive nodes.
        for (const auto& node : router_->alive_nodes()) {
            resp = forward_to_storage(node, req);
            if (resp.ok || resp.status_code != 404) {
                handler_id = node.id;
                finish(resp.ok, resp.status_code);
                return resp;
            }
        }
        resp.ok = false;
        resp.error = "job not found on cluster";
        resp.status_code = 404;
        finish(false, 404);
        return resp;
    }

    std::string shard_key;
    if (auto key = sp::common::extract_shard_key(req.body)) {
        shard_key = *key;
    }

    StorageNode* node = router_->pick_for_key(shard_key);
    if (!node) {
        resp.ok = false;
        resp.error = "no storage nodes available";
        resp.status_code = 503;
        finish(false, 503);
        return resp;
    }

    handler_id = node->id;
    std::lock_guard lock(forward_mu_);
    resp = forward_to_storage(*node, req);
    finish(resp.ok, resp.status_code);
    return resp;
}

}  // namespace sp::entrypoint
