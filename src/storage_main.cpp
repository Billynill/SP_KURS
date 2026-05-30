#include "common/safe.hpp"
#include "net/socket.hpp"
#include "server/request_handler.hpp"
#include "server/tcp_server.hpp"

#include <filesystem>
#include <iostream>
#include <string>

namespace {

struct StorageConfig {
    uint16_t port{9101};
    std::string node_id{"storage-0"};
    std::filesystem::path data_root{"data/shard0"};
    std::filesystem::path access_log{"logs/storage_access.log"};
};

StorageConfig parse_args(int argc, char** argv) {
    StorageConfig cfg;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            cfg.port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--id" && i + 1 < argc) {
            cfg.node_id = argv[++i];
        } else if (arg == "--data" && i + 1 < argc) {
            cfg.data_root = argv[++i];
        } else if (arg == "--log" && i + 1 < argc) {
            cfg.access_log = argv[++i];
        }
    }
    return cfg;
}

}  // namespace

int main(int argc, char** argv) {
    sp::common::install_crash_guards();
    int exit_code = 0;

    sp::common::run_safe(
        [&]() {
            if (!sp::net::init_network()) {
                std::cerr << "Network init failed\n";
                exit_code = 1;
                return;
            }

            const StorageConfig cfg = parse_args(argc, argv);
            std::filesystem::create_directories(cfg.data_root);
            std::filesystem::create_directories(cfg.data_root / "databases");
            std::filesystem::create_directories(cfg.data_root / "auth");

            auto handler = std::make_shared<sp::server::RequestHandler>(
                cfg.node_id, cfg.data_root.string(), cfg.access_log);

            sp::server::TcpServer server(cfg.port, [handler](const sp::common::Request& req) {
                return handler->handle(req);
            });

            if (!server.start()) {
                sp::net::shutdown_network();
                exit_code = 1;
                return;
            }

            std::cout << "Storage node " << cfg.node_id << " listening on " << cfg.port
                      << " data=" << cfg.data_root << '\n';

            std::string line;
            while (std::getline(std::cin, line)) {
                if (line == "quit" || line == "exit") {
                    break;
                }
            }

            server.stop();
            sp::net::shutdown_network();
        },
        nullptr);

    return exit_code;
}
