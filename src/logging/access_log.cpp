#include "logging/access_log.hpp"

#include "common/json_util.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace sp::logging {

AccessLog::AccessLog(std::filesystem::path log_file) : file_(std::move(log_file)) {
    if (file_.has_parent_path()) {
        std::filesystem::create_directories(file_.parent_path());
    }
}

std::string AccessLog::format_time(const std::chrono::system_clock::time_point& tp) {
    const auto tt = std::chrono::system_clock::to_time_t(tp);
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch()) % 1000;
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &tt);
#else
    localtime_r(&tt, &tm_buf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%dT%H:%M:%S") << '.' << std::setw(3)
        << std::setfill('0') << ms.count();
    return oss.str();
}

void AccessLog::write(const AccessRecord& rec) {
    std::ostringstream line;
    line << format_time(rec.started) << '|' << format_time(rec.finished) << '|'
         << sp::common::json_escape(rec.client_id) << '|'
         << sp::common::json_escape(rec.handler_id) << '|' << rec.status_code << '|'
         << sp::common::json_escape(rec.request_body) << '\n';

    std::lock_guard lock(mu_);
    std::ofstream out(file_, std::ios::app);
    if (out) {
        out << line.str();
    }
}

}  // namespace sp::logging
