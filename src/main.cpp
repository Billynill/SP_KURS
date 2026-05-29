#include "query/engine.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

void print_result(const sp::query::ExecutionResult& r) {
    if (!r.ok) {
        std::cout << "ERROR: " << r.error << '\n';
        return;
    }
    if (!r.output.empty()) std::cout << r.output << '\n';
}

std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

int main(int argc, char** argv) {
    const std::string data_root = "data";
    sp::query::QueryEngine engine(data_root, "sp-dbms-dev-secret-change-me");

    if (argc > 1) {
        const std::string script = read_file(argv[1]);
        print_result(engine.execute_script(script));
        return 0;
    }

    std::cout << "SP DBMS interactive mode. End commands with ';'. Empty line to quit.\n";
    std::string line;
    std::string buffer;
    while (true) {
        std::cout << "sp> " << std::flush;
        if (!std::getline(std::cin, line)) break;
        if (line.empty() && buffer.empty()) break;
        if (line.empty() && !buffer.empty()) continue;
        buffer += line;
        if (buffer.find(';') == std::string::npos) {
            buffer.push_back('\n');
            continue;
        }
        print_result(engine.execute_script(buffer));
        buffer.clear();
    }
    return 0;
}
