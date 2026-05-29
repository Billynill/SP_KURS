#pragma once

#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>

namespace sp::logging {

struct AccessRecord {
    std::string request_body;
    std::string client_id;
    std::string handler_id;
    std::chrono::system_clock::time_point started;
    std::chrono::system_clock::time_point finished;
    int status_code{200};
};

class AccessLog {
public:
    explicit AccessLog(std::filesystem::path log_file);

    void write(const AccessRecord& rec);

private:
    std::filesystem::path file_;
    std::mutex mu_;

    static std::string format_time(const std::chrono::system_clock::time_point& tp);
};

}  // namespace sp::logging
