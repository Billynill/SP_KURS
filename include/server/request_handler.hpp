#pragma once

#include "common/protocol.hpp"
#include "logging/access_log.hpp"
#include "server/async_jobs.hpp"
#include "server/query_executor.hpp"
#include "telemetry/metrics.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace sp::server {

class RequestHandler {
public:
    RequestHandler(std::string node_id, std::string data_root, std::filesystem::path access_log_path);

    sp::common::Response handle(const sp::common::Request& req);

private:
    std::string node_id_;
    std::unique_ptr<IQueryExecutor> executor_;
    AsyncJobManager jobs_;
    sp::logging::AccessLog access_log_;
    sp::telemetry::MetricsCollector metrics_;

    sp::common::Response handle_status(const std::string& job_id) const;
};

}  // namespace sp::server
