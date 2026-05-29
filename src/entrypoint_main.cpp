#include "common/safe.hpp"
#include "entrypoint/entrypoint_handler.hpp"
#include "entrypoint/heartbeat.hpp"
#include "entrypoint/shard_router.hpp"
#include "net/socket.hpp"
#include "server/tcp_server.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

namespace {

struct EntryConfig {
    uint16_t port{9000};
    std::filesystem::path access_log{"logs/entrypoint_access.log"};
    std::chrono::milliseconds heartbeat_interval{3000};
    std::vector<sp::entrypoint::StorageNode> nodes = {
        {"storage-0", "127.0.0.1", 9101, "sp_storage --port 9101 --id storage-0 --data data/shard0"},
        {"storage-1", "127.0.0.1", 9102, "sp_storage --port 9102 --id storage-1 --data data/shard1"},
    };
};

EntryConfig parse_args(int argc, char** argv) {
    EntryConfig cfg;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            cfg.port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--log" && i + 1 < argc) {
            cfg.access_log = argv[++i];
        } else if (arg == "--heartbeat-ms" && i + 1 < argc) {
            cfg.heartbeat_interval = std::chrono::milliseconds(std::stoi(argv[++i]));
        } else if (arg == "--add-node" && i + 3 < argc) {
            sp::entrypoint::StorageNode n;
            n.id = argv[++i];
            n.host = argv[++i];
            n.port = static_cast<uint16_t>(std::stoi(argv[++i]));
            cfg.nodes.push_back(std::move(n));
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

            const EntryConfig cfg = parse_args(argc, argv);
            sp::entrypoint::ShardRouter router;
            router.set_nodes(cfg.nodes);

            sp::entrypoint::HeartbeatMonitor heartbeat(&router, cfg.heartbeat_interval);
            heartbeat.start();

            auto handler = std::make_shared<sp::entrypoint::EntrypointHandler>(&router, cfg.access_log);

            sp::server::TcpServer server(cfg.port, [handler](const sp::common::Request& req) {
                return handler->handle(req);
            });

            if (!server.start()) {
                heartbeat.stop();
                sp::net::shutdown_network();
                exit_code = 1;
                return;
            }

            std::cout << "Entrypoint listening on " << cfg.port << " nodes=" << cfg.nodes.size()
                      << '\n';

            std::atomic<bool> telemetry_running{true};
            std::thread telemetry_thread([&]() {
                while (telemetry_running) {
                    sp::common::Request mreq;
                    mreq.type = sp::common::MessageType::Metrics;
                    mreq.client_id = "telemetry";
                    const auto snap = handler->handle(mreq);
                    if (!snap.data.empty()) {
                        std::cout << "[telemetry] " << snap.data << '\n';
                    }
                    std::this_thread::sleep_for(std::chrono::seconds(5));
                }
            });

            std::string line;
            while (std::getline(std::cin, line)) {
                if (line.rfind("ADD_NODE ", 0) == 0) {
                    std::istringstream iss(line.substr(9));
                    sp::entrypoint::StorageNode n;
                    iss >> n.id >> n.host >> n.port;
                    router.add_node(std::move(n));
                    std::cout << "Node added\n";
                } else if (line.rfind("DROP_NODE ", 0) == 0) {
                    const std::string id = line.substr(10);
                    router.remove_node(id);
                    std::cout << "Node removed\n";
                } else if (line == "quit" || line == "exit") {
                    break;
                }
            }

            telemetry_running = false;
            if (telemetry_thread.joinable()) {
                telemetry_thread.join();
            }
            heartbeat.stop();
            server.stop();
            sp::net::shutdown_network();
        },
        nullptr);

    return exit_code;
}
