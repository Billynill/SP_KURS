#pragma once

#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

namespace sp::server {

enum class JobStatus { Pending, Running, Completed, Failed };

struct JobInfo {
    std::string id;
    JobStatus status{JobStatus::Pending};
    std::string result;
    std::string error;
    int status_code{200};
};

class AsyncJobManager {
public:
    std::string enqueue(std::function<std::string()> work);

    JobInfo get(const std::string& job_id) const;

private:
    mutable std::mutex mu_;
    std::unordered_map<std::string, JobInfo> jobs_;
};

}  // namespace sp::server
