#pragma once
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace response {
// Persistent per-world workers. Each writes only whole planes, each
// plane retains pair order, reductions happen in plane order on the owner.
// At rest (including when paused in the game) there is no spin waiting.
class Team {
    std::mutex mx;
    std::condition_variable start, finished;
    std::vector<std::thread> threads;
    std::function<void(int)> work;
    unsigned long long epoch = 0;
    int left = 0;
    bool stop = false;

    void loop(int id) {
        std::unique_lock lock(mx);
        unsigned long long seen = 0;
        for (;;) {
            start.wait(lock, [&] { return stop || epoch != seen; });
            if (stop)
                return;
            seen = epoch;
            lock.unlock();
            work(id);
            lock.lock();
            if (!--left)
                finished.notify_one();
        }
    }
    void close() {
        {
            std::lock_guard lock(mx);
            stop = true;
        }
        start.notify_all();
        for (auto &t : threads)
            t.join();
    }

  public:
    const int size;
    explicit Team(int n) : size(n) {
        try {
            for (int i = 1; i < size; i++)
                threads.emplace_back([this, i] { loop(i); });
        } catch (...) {
            close();
            throw;
        }
    }
    ~Team() { close(); }
    template <class F> void run(F fn) {
        static_assert(std::is_nothrow_invocable_v<F, int>);
        if (size == 1) {
            fn(0);
            return;
        }
        {
            std::lock_guard lock(mx);
            work = fn;
            left = size - 1;
            ++epoch;
        }
        start.notify_all();
        fn(0);
        std::unique_lock lock(mx);
        finished.wait(lock, [&] { return left == 0; });
    }
};
} // namespace response
