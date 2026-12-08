#include "RealtimeExchange.h"
#include <atomic>
#include <iostream>
#include <thread>
#include <cstdlib>
struct State {
    int id;
    std::atomic<int> &destroyed;
    State(int i, std::atomic<int> &d) : id(i), destroyed(d) {}
    ~State() {
        ++destroyed;
    }
};
int main() {
    std::atomic<int> destroyed{0};
    std::atomic<bool> done{false};
    constexpr int n = 100000;
    {
        organ::RealtimeExchange<State> exchange;
        std::thread audio([&] {
            int last = 0;
            while (!done.load()) {
                bool changed;
                auto *p = exchange.consume(changed);
                if (p) {
                    if (p->id < last || p->id > n)
                        std::abort();
                    last = p->id;
                }
            }
            bool changed;
            auto *p = exchange.consume(changed);
            if (!p || p->id != n)
                std::abort();
        });
        std::thread collector([&] {
            while (!done.load()) {
                exchange.reclaim();
                std::this_thread::yield();
            }
        });
        for (int i = 1; i <= n; ++i)
            exchange.publish(std::make_unique<State>(i, destroyed));
        done.store(true);
        audio.join();
        collector.join();
        exchange.reclaim();
    }
    if (destroyed != n)
        return 1;
    std::cout << "PASS: 100000 publications, concurrent reclaim, exact destruction count\n";
}
