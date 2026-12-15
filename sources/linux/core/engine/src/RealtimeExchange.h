#pragma once
#include <atomic>
#include <memory>
#include <utility>
namespace organ {
// Single audio consumer, any serialized control producers. Publish and reclaim
// may allocate/delete; consume never does. Stop the audio consumer before destruction.
template <class T> class RealtimeExchange {
    struct Node {
        std::unique_ptr<T> value;
        Node *next = nullptr;
        explicit Node(std::unique_ptr<T> v) : value(std::move(v)) {}
    };
    static_assert(std::atomic<Node *>::is_always_lock_free,
                  "Realtime pointer exchange requires lock-free pointers");
    std::atomic<Node *> pending_{nullptr}, retired_{nullptr};
    Node *current_ = nullptr;
    // audio thread only
public:
    RealtimeExchange() = default;
    RealtimeExchange(const RealtimeExchange &) = delete;
    RealtimeExchange &operator=(const RealtimeExchange &) = delete;
    ~RealtimeExchange() {
        delete pending_.exchange(nullptr);
        delete current_;
        reclaim();
    }
    void publish(std::unique_ptr<T> value) {
        auto next = std::make_unique<Node>(std::move(value));
        delete pending_.exchange(next.release(), std::memory_order_acq_rel);
        reclaim();
    }
    // The returned pointer belongs to the consumer until the next exchange.
    // The retired list transfers destruction to the producer; never delete here.
    T *consume(bool &changed) noexcept {
        Node *next = pending_.exchange(nullptr, std::memory_order_acq_rel);
        changed = next != nullptr;
        if (next) {
            Node *old = current_;
            current_ = next;
            if (old) {
                Node *head = retired_.load(std::memory_order_relaxed);
                do {
                    old->next = head;
                } while (!retired_.compare_exchange_weak(head, old, std::memory_order_release,
                                                         std::memory_order_relaxed));
            }
        }
        return current_ ? current_->value.get() : nullptr;
    }
    // Atomically detach retired engines and destroy them outside the audio thread.
    void reclaim() noexcept {
        Node *n = retired_.exchange(nullptr, std::memory_order_acquire);
        while (n) {
            Node *next = n->next;
            delete n;
            n = next;
        }
    }
};
}
