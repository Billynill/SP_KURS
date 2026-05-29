#include "server/async_jobs.hpp"

#include "common/guid.hpp"
#include "common/safe.hpp"

#include <thread>

namespace sp::server {

std::string AsyncJobManager::enqueue(std::function<std::string()> work) {
    const std::string id = sp::common::generate_uuid_v4();
    {
        std::lock_guard lock(mu_);
        jobs_[id] = JobInfo{id, JobStatus::Pending, {}, {}, 202};
    }

    std::thread([this, id, w = std::move(work)]() mutable {
        {
            std::lock_guard lock(mu_);
            jobs_[id].status = JobStatus::Running;
        }
        const std::string result = sp::common::run_safe_string([&]() { return w(); });
        std::lock_guard lock(mu_);
        auto& job = jobs_[id];
        if (result.find(R"("ok":false)") != std::string::npos) {
            job.status = JobStatus::Failed;
            job.error = result;
            job.status_code = 500;
        } else {
            job.status = JobStatus::Completed;
            job.result = result;
            job.status_code = 200;
        }
    }).detach();

    return id;
}

JobInfo AsyncJobManager::get(const std::string& job_id) const {
    std::lock_guard lock(mu_);
    const auto it = jobs_.find(job_id);
    if (it == jobs_.end()) {
        return JobInfo{job_id, JobStatus::Failed, {}, "job not found", 404};
    }
    return it->second;
}

}  // namespace sp::server
