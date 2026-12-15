#include "MidiStream.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace studio {

    bool MidiStream::write(const float* left, const float* right, unsigned frames,
                           const std::atomic<bool>& cancel) {
        for (unsigned offset = 0; offset < frames;) {
            if (cancel.load(std::memory_order_relaxed)) return false;
            auto head = head_.load(std::memory_order_relaxed);
            const auto tail = tail_.load(std::memory_order_acquire);
            const unsigned space = capacity - (head - tail);
            if (!space) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                continue;
            }
            const auto count = std::min(frames - offset, space);
            for (unsigned i = 0; i < count; ++i, ++head, ++offset) {
                const auto index = 2 * (head % capacity);
                samples_[index] = left[offset];
                samples_[index + 1] = right[offset];
            }
            head_.store(head, std::memory_order_release);
        }
        return true;
    }

    unsigned MidiStream::read(float* output, unsigned frames) noexcept {
        auto tail = tail_.load(std::memory_order_relaxed);
        const auto count = std::min(frames, head_.load(std::memory_order_acquire) - tail);
        for (unsigned i = 0; i < count; ++i, ++tail) {
            const auto index = 2 * (tail % capacity);
            output[2 * i] = samples_[index];
            output[2 * i + 1] = samples_[index + 1];
        }
        tail_.store(tail, std::memory_order_release);
        return count;
    }

} // namespace studio
