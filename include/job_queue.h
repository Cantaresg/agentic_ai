#pragma once

#include <functional>

class JobQueue {
public:
    // Current Phase 4 policy: single in-flight GPU job.
    static void ExecuteSingle(const std::function<void()>& job);
};