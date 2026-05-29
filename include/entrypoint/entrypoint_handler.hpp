#pragma once

#include "common/protocol.hpp"
#include "entrypoint/shard_router.hpp"
#include "logging/access_log.hpp"
#include "telemetry/metrics.hpp"

#include <filesystem>
#include <memory>
#include <mutex>

namespace sp::entrypoint {

class EntrypointHandler {
public:
    EntrypointHandler(ShardRouter* router, std::filesystem::path access_log_path);

    sp::common::Response handle(const sp::common::Request& req);

private:
    ShardRouter* router_;
    sp::logging::AccessLog access_log_;
    sp::telemetry::MetricsCollector metrics_;
    std::mutex forward_mu_;

    sp::common::Response forward_to_storage(const StorageNode& node,
                                            const sp::common::Request& req);
};

}  // namespace sp::entrypoint
