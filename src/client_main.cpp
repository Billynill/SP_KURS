#include "client/dbms_client.hpp"
#include "common/guid.hpp"
#include "common/safe.hpp"
#include "net/socket.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

struct ClientConfig {
    std::string host{"127.0.0.1"};
    uint16_t port{9000};
};

ClientConfig parse_env(int argc, char** argv) {
    ClientConfig cfg;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--host" && i + 1 < argc) {
            cfg.host = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            cfg.port = static_cast<uint16_t>(std::stoi(argv[++i]));
        }
    }
    return cfg;
}

// Read SQL statements terminated by ';' from stream (multi-line supported).
bool read_statement(std::istream& in, std::string& statement) {
    statement.clear();
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() && statement.empty()) {
            continue;
        }
        if (!statement.empty()) {
            statement.push_back('\n');
        }
        statement += line;
        if (!line.empty() && line.back() == ';') {
            return true;
        }
    }
    return !statement.empty();
}

void print_response(const std::string& resp) {
    std::cout << resp << '\n';
}

int run_script(sp::client::DbmsClient& client, const std::filesystem::path& script) {
    std::ifstream in(script);
    if (!in) {
        std::cerr << "Cannot open script: " << script << '\n';
        return 1;
    }
    std::string stmt;
    while (read_statement(in, stmt)) {
        std::string out;
        int code = 0;
        if (!client.execute_line(stmt, out, code)) {
            std::cerr << out << '\n';
        } else {
            print_response(out);
        }
    }
    return 0;
}

int run_interactive(sp::client::DbmsClient& client) {
    std::cout << "SP DBMS client (commands end with ';', exit to quit)\n";
    std::string stmt;
    while (read_statement(std::cin, stmt)) {
        if (stmt == "exit;" || stmt == "quit;") {
            break;
        }
        std::string out;
        int code = 0;
        if (!client.execute_line(stmt, out, code)) {
            std::cerr << out << '\n';
        } else {
            print_response(out);
        }
    }
    return 0;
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

            const ClientConfig cfg = parse_env(argc, argv);
            const std::string client_id = sp::common::generate_uuid_v4();
            sp::client::DbmsClient client(cfg.host, cfg.port, client_id);

            // Batch mode: first non-option argument is script path.
            std::filesystem::path script;
            bool batch = false;
            for (int i = 1; i < argc; ++i) {
                const std::string arg = argv[i];
                if (arg == "--host" || arg == "--port") {
                    ++i;
                    continue;
                }
                script = arg;
                batch = true;
                break;
            }

            if (batch) {
                exit_code = run_script(client, script);
            } else {
                exit_code = run_interactive(client);
            }

            sp::net::shutdown_network();
        },
        nullptr);

    return exit_code;
}
