#pragma once
#include "ScopedDenormals.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace organ {
// Optional cooperative pool. The caller also claims jobs. No worker owns a
// pipe belonging to another job. This is soft realtime, not a hard deadline
// guarantee: an OS-preempted worker can delay completion of its claimed job.
class RenderWorkers {
public:
    explicit RenderWorkers(int total) {
        try {
            for (int i = 1; i < total; ++i)
                threads.emplace_back([this] { worker(); });
        } catch (...) {
            stop();
            throw;
        }
    }
    ~RenderWorkers() { stop(); }
    int size() const noexcept { return int(threads.size()) + 1; }
    template<class F> void run(int jobs, F &f) noexcept {
        if (jobs <= 1 || threads.empty()) {
            for (int i = 0; i < jobs; ++i) f(i);
            return;
        }
        context = &f;
        invoke = [](void *p, int i) noexcept { (*static_cast<F *>(p))(i); };
        count = jobs;
        next.store(0, std::memory_order_relaxed);
        remaining.store(jobs, std::memory_order_relaxed);
        // Workers only inspect the context after acquiring the generation.
        generation.fetch_add(1, std::memory_order_release);
        admission.store(0, std::memory_order_release);
        wake.notify_all();
        claim();
        while (remaining.load(std::memory_order_acquire) != 0)
            std::this_thread::yield();
        // Each worker must finish its claim loop before the next publication.
        // A worker that missed this generation does not touch the old context.
        admission.fetch_or(closed, std::memory_order_acq_rel);
        while (admission.load(std::memory_order_acquire) != closed)
            std::this_thread::yield();
    }
private:
    void stop() noexcept {
        stopping.store(true, std::memory_order_release);
        wake.notify_all();
        for (auto &t : threads) if (t.joinable()) t.join();
    }
    void claim() noexcept {
        for (;;) {
            const int i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= count) break;
            invoke(context, i);
            remaining.fetch_sub(1, std::memory_order_acq_rel);
        }
    }
    void worker() noexcept {
        ScopedDenormals denormals;
        unsigned seen = 0;
        while (!stopping.load(std::memory_order_acquire)) {
            const unsigned current = generation.load(std::memory_order_acquire);
            if (current != seen) {
                // Publication is guarded by a generation handshake below.
                auto state = admission.load(std::memory_order_acquire);
                while (!(state & closed)) {
                    if (admission.compare_exchange_weak(state, state + 1, std::memory_order_acq_rel)) {
                        if (generation.load(std::memory_order_acquire) == current &&
                            remaining.load(std::memory_order_acquire) != 0)
                            claim();
                        admission.fetch_sub(1, std::memory_order_release);
                        break;
                    }
                }
                seen = current;
            } else {
                std::unique_lock<std::mutex> lock(waitMutex);
                wake.wait_for(lock, std::chrono::microseconds(100), [&] {
                    return stopping.load(std::memory_order_acquire) ||
                           generation.load(std::memory_order_acquire) != seen;
                });
            }
        }
    }
    std::vector<std::thread> threads;
    std::mutex waitMutex;
    std::condition_variable wake;
    std::atomic<bool> stopping{false};
    std::atomic<unsigned> generation{0};
    std::atomic<int> next{0}, remaining{0};
    static constexpr unsigned closed = 1u << 31;
    std::atomic<unsigned> admission{closed};
    int count = 0;
    void *context = nullptr;
    void (*invoke)(void *, int) noexcept = nullptr;
};
}
