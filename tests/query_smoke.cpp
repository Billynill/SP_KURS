#include "query/engine.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

int main() {
    const auto root = std::filesystem::temp_directory_path() / "sp_query_smoke";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);

    sp::query::QueryEngine engine(root, "test-secret");

    auto r = engine.execute_script(R"(
CREATE USER admin PASSWORD "secret";
LOGIN admin PASSWORD "secret";
GRANT DROP_DATABASE ON school TO USER admin;
CREATE DATABASE school;
USE school;
GRANT READ ON school TO USER admin;
GRANT WRITE ON school TO USER admin;
GRANT CREATE_TABLE ON school TO USER admin;
CREATE GROUP admins;
ADD USER admin TO GROUP admins;
SET DEFAULT READ ON school FOR GROUP admins;
CREATE TABLE users (id INT INDEXED, name STRING NOT NULL);
INSERT INTO users (id, name) VALUE (1, "Ann"), VALUE (2, "Bob");
SELECT * FROM users WHERE id == 1;
SELECT COUNT(id) AS cnt FROM users;
SELECT name FROM users WHERE name LIKE "^A";
)");
    if (!r.ok) {
        std::cerr << "FAIL: " << r.error << '\n';
        return 1;
    }
    if (r.output.find('[') == std::string::npos) {
        std::cerr << "expected JSON output, got: " << r.output << '\n';
        return 1;
    }
    std::cout << "query_smoke OK\n";
    return 0;
}
