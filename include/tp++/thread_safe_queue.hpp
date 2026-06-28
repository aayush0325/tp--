#pragma once

#include <mutex>
#include <queue>
#include <condition_variable>
#include <optional>

template<typename T>
class thread_safe_queue {
private:
    mutable std::mutex mtx;
    std::condition_variable cv;
    std::queue<T> q;
    bool closed = false;

public:
    void push(T item) {
        {
            std::lock_guard<std::mutex> lk(mtx);
            q.push(std::move(item));
        }
        cv.notify_one();
    }

    std::optional<T> pop() {
        std::unique_lock<std::mutex> lk(mtx);
        cv.wait(lk, [this] { return closed || !q.empty(); });
        if (q.empty()) return std::nullopt;
        T item = std::move(q.front());
        q.pop();
        return item;
    }

    std::optional<T> try_pop() {
        std::lock_guard<std::mutex> lk(mtx);
        if (q.empty()) return std::nullopt;
        T item = std::move(q.front());
        q.pop();
        return item;
    }

    void close() {
        {
            std::lock_guard<std::mutex> lk(mtx);
            closed = true;
        }
        cv.notify_all();
    }
};
