#include "job_queue.h"

#include <mutex>

namespace {
std::mutex g_single_job_mutex;
}

void JobQueue::ExecuteSingle(const std::function<void()>& job) {
    std::lock_guard<std::mutex> lock(g_single_job_mutex);
    job();
}