#pragma once

#include <tp++/thread_safe_queue.hpp>
#include <memory>
#include <atomic>
#include <thread>
#include <vector>
#include <functional>
#include <mutex>
#include <iostream>

class thread_pool {
private:
    std::unique_ptr<thread_safe_queue<std::function<void()>>> tsq;
    std::vector<std::thread> workers;
    std::atomic<bool> running{true};
    std::mutex lifecycle_mtx;

    void worker_loop() {
        while (true) {
            auto task = tsq->pop();
            if (!task) return;
            try {
                (*task)();
            } catch (const std::exception &e) {
                std::cerr << e.what() << std::endl;
            } catch (...) {
                std::cerr << "An error has occurred" << std::endl;
            }
        }
    }

public:
    explicit thread_pool(uint8_t num_threads) {
        tsq = std::make_unique<thread_safe_queue<std::function<void()>>>();
        workers.reserve(num_threads);
        for (uint8_t i = 0; i < num_threads; ++i) {
            workers.emplace_back([this] { worker_loop(); });
        }
    }

    ~thread_pool() {
        close();
    }

    thread_pool(const thread_pool &) = delete;
    thread_pool &operator=(const thread_pool &) = delete;
    thread_pool(thread_pool &&) = delete;
    thread_pool &operator=(thread_pool &&) = delete;

    void close() {
        {
            std::lock_guard<std::mutex> lk(lifecycle_mtx);
            if (!running.exchange(false)) return;
        }
        tsq->close();
        for (auto &t : workers) {
            if (t.joinable()) t.join();
        }
    }

    void submit(std::function<void()> f) {
        std::lock_guard<std::mutex> lk(lifecycle_mtx);
        if (!running) return;
        tsq->push(std::move(f));
    }
};
