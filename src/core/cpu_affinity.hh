#pragma once

#include <cstdint>

#ifndef _WIN32
#include <unistd.h>
#endif

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#endif

#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#endif

#ifdef _WIN32
#include <windows.h>
#endif

namespace scylla {

// pin current thread to a specific CPU core
// return true on success, false on failure
inline bool pin_this_thread(uint32_t cpu_id) {
#ifdef __linux__
    // Linux: use pthread_setaffinity_np
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(cpu_id, &cpuset);
    return pthread_setaffinity_np(pthread_self(), sizeof(cpuset), &cpuset) == 0;

#elif defined(__APPLE__)
    // macOS: use thread_policy_set with affinity tag
    // Note: macOS doesn't guarantee hard pinning, it's a hint to the scheduler
    thread_affinity_policy_data_t policy = { static_cast<integer_t>(cpu_id + 1) };
    thread_port_t mach_thread = pthread_mach_thread_np(pthread_self());
    kern_return_t ret = thread_policy_set(
        mach_thread,
        THREAD_AFFINITY_POLICY,
        reinterpret_cast<thread_policy_t>(&policy),
        THREAD_AFFINITY_POLICY_COUNT
    );
    return ret == KERN_SUCCESS;

#elif defined(_WIN32)
    // Windows: use SetThreadAffinityMask
    DWORD_PTR mask = 1ULL << cpu_id;
    return SetThreadAffinityMask(GetCurrentThread(), mask) != 0;

#else
    // Unsupported platform
    (void)cpu_id;
    return false;
#endif
}

// get number of available CPU cores
inline uint32_t get_cpu_count() {
#ifdef _WIN32
    SYSTEM_INFO sysinfo;
    GetSystemInfo(&sysinfo);
    return sysinfo.dwNumberOfProcessors;
#else
    return static_cast<uint32_t>(sysconf(_SC_NPROCESSORS_ONLN));
#endif
}

}