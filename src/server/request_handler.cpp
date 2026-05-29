#include "server/request_handler.hpp"

#include "common/json_util.hpp"
#include "common/protocol.hpp"

#include <sstream>

namespace sp::server {

namespace {

std::string job_status_json(const JobInfo& job) {
    std::ostringstream oss;
    oss << R"({"job_id":")" << sp::common::json_escape(job.id) << R"(","status":)";
    switch (job.status) {
        case JobStatus::Pending:
            oss << "\"pending\"";
            break;
        case JobStatus::Running:
            oss << "\"running\"";
            break;
        case JobStatus::Completed:
            oss << "\"completed\"";
            break;
        case JobStatus::Failed:
            oss << "\"failed\"";
            break;
    }
    if (!job.result.empty()) {
        if (job.result.front() == '{' || job.result.front() == '[') {
            oss << R"(,"result":)" << job.result;
        } else {
            oss << R"(,"result":")" << sp::common::json_escape(job.result) << '"';
        }
    }
    if (!job.error.empty()) {
        oss << R"(,"error":")" << sp::common::json_escape(job.error) << '"';
    }
    oss << '}';
    return oss.str();
}

}  // namespace

RequestHandler::RequestHandler(std::string node_id, std::string data_root,
                               std::filesystem::path access_log_path)
    : node_id_(std::move(node_id)),
      executor_(std::make_unique<StorageQueryExecutor>(std::move(data_root))),
      access_log_(std::move(access_log_path)) {}

sp::common::Response RequestHandler::handle_status(const std::string& job_id) const {
    const JobInfo job = jobs_.get(job_id);
    sp::common::Response resp;
    resp.ok = job.status == JobStatus::Completed;
    resp.status_code = job.status_code;
    resp.data = job_status_json(job);
    if (job.status == JobStatus::Failed && job.status_code == 404) {
        resp.ok = false;
        resp.error = job.error;
    }
    return resp;
}

sp::common::Response RequestHandler::handle(const sp::common::Request& req) {
    const auto started_sys = std::chrono::system_clock::now();
    const auto started = std::chrono::steady_clock::now();

    sp::common::Response resp;
    const std::string handler_id = req.handler_id.empty() ? node_id_ : req.handler_id;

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

    if (req.type == sp::common::MessageType::Ping) {
        resp.data = "PONG";
        finish(true, 200);
        return resp;
    }

    if (req.type == sp::common::MessageType::Metrics) {
        resp.data = metrics_.to_json();
        finish(true, 200);
        return resp;
    }

    if (req.type == sp::common::MessageType::Status) {
        resp = handle_status(req.body);
        finish(resp.ok, resp.status_code);
        return resp;
    }

    const bool async = req.prefer_async || sp::common::is_long_running_query(req.body);
    if (async) {
        const std::string sql = req.body;
        const std::string job_id = jobs_.enqueue([this, sql]() { return executor_->execute(sql); });
        resp.ok = true;
        resp.async = true;
        resp.job_id = job_id;
        resp.status_code = 202;
        resp.data = R"({"message":"accepted"})";
        finish(true, 202);
        return resp;
    }

    resp.data = executor_->execute(req.body);
    const bool ok = resp.data.find(R"("ok":false)") == std::string::npos;
    finish(ok, ok ? 200 : 400);
    resp.ok = ok;
    return resp;
}

}  // namespace sp::server
