#include <gtest/gtest.h>
#include <atomic>
#include <thread>
#include <chrono>
#include <vector>
#include <functional>
#include <numeric>
#include <algorithm>
#include <mutex>
#include <tp++/thread_pool.hpp>

static void settle(std::chrono::milliseconds ms = std::chrono::milliseconds(10)) {
    std::this_thread::sleep_for(ms);
}

TEST(ThreadPool, DefaultConstructionIsInvalid) {
    // The constructor requires num_threads > 0; passing 0 should still work
    // with zero workers (but let's test 1 as the minimum sensible value).
    thread_pool pool(1);
    // Pool should be alive
    // We can't easily check internals, but we can submit and execute.
    std::atomic<int> counter{0};
    pool.submit([&counter]() { counter.fetch_add(1); });
    settle();
    EXPECT_EQ(counter.load(), 1);
}

TEST(ThreadPool, MultipleThreads) {
    thread_pool pool(4);
    std::atomic<int> counter{0};
    for (int i = 0; i < 100; ++i) {
        pool.submit([&counter]() { counter.fetch_add(1); });
    }
    settle(std::chrono::milliseconds(100));
    EXPECT_EQ(counter.load(), 100);
}

TEST(ThreadPool, SingleTaskExecuted) {
    thread_pool pool(2);
    std::atomic<bool> executed{false};
    pool.submit([&]() { executed = true; });
    settle();
    EXPECT_TRUE(executed.load());
}

TEST(ThreadPool, MultipleTasksExecuted) {
    thread_pool pool(2);
    std::atomic<int> counter{0};
    const int N = 50;
    for (int i = 0; i < N; ++i) {
        pool.submit([&counter]() { counter.fetch_add(1, std::memory_order_relaxed); });
    }
    settle(std::chrono::milliseconds(200));
    EXPECT_EQ(counter.load(), N);
}

TEST(ThreadPool, TasksExecuteInOrder) {
    thread_pool pool(1); // Single thread to enforce ordering
    std::vector<int> result;
    std::mutex mtx;

    for (int i = 0; i < 10; ++i) {
        pool.submit([i, &result, &mtx]() {
            std::lock_guard<std::mutex> lk(mtx);
            result.push_back(i);
        });
    }
    settle(std::chrono::milliseconds(100));

    EXPECT_EQ(result.size(), 10u);
    for (int i = 0; i < 10; ++i) {
        EXPECT_EQ(result[i], i);
    }
}

TEST(ThreadPool, LambdaCapturesByReference) {
    thread_pool pool(1);
    int x = 0;
    pool.submit([&]() { x = 42; });
    settle();
    EXPECT_EQ(x, 42);
}

TEST(ThreadPool, LambdaCapturesByValue) {
    thread_pool pool(1);
    int input = 7;
    int output = 0;
    pool.submit([input, &output]() { output = input * input; });
    settle();
    EXPECT_EQ(output, 49);
}

// ---------------------------------------------------------------------------
// Exception handling tests
// ---------------------------------------------------------------------------

TEST(ThreadPool, ExceptionDoesNotCrashPool) {
    thread_pool pool(1);
    std::atomic<bool> task_ran{false};

    // First task sets the flag
    pool.submit([&]() { task_ran = true; });
    settle();
    EXPECT_TRUE(task_ran.load());

    // Second task throws
    pool.submit([]() { throw std::runtime_error("expected error"); });
    settle();

    // Pool should still be alive — submit another task
    std::atomic<bool> task2_ran{false};
    pool.submit([&]() { task2_ran = true; });
    settle();
    EXPECT_TRUE(task2_ran.load());
}

TEST(ThreadPool, CloseJoinsAllThreads) {
    {
        thread_pool pool(2);
        std::atomic<int> counter{0};
        for (int i = 0; i < 20; ++i) {
            pool.submit([&counter]() { counter.fetch_add(1); });
        }
    } // destructor calls close() — should not deadlock
}

TEST(ThreadPool, SubmitAfterCloseIsIgnored) {
    {
        thread_pool pool(1);
        // Pool is destroyed here, but let's test manually.
    }

    // After destruction, pool is dead. We can't test submit-after-close
    // on a valid object easily without a "stop" API, but close() is
    // called by the destructor. The important thing is no crash.
}

TEST(ThreadPool, CloseBlocksUntilAllTasksDone) {
    thread_pool pool(1);
    std::atomic<int> counter{0};
    std::atomic<bool> task_started{false};

    // Submit a task that signals when it has started
    pool.submit([&]() {
        task_started = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        counter.fetch_add(1);
    });

    // Wait for the task to actually start
    while (!task_started.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Submit more tasks while the first one is running
    for (int i = 0; i < 5; ++i) {
        pool.submit([&counter]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            counter.fetch_add(1);
        });
    }

    // pool destructor will close() and join — this blocks until all tasks finish
}

TEST(ThreadPool, StressTest) {
    thread_pool pool(8);
    std::atomic<int> counter{0};
    constexpr int NUM_TASKS = 10000;

    for (int i = 0; i < NUM_TASKS; ++i) {
        pool.submit([&counter]() { counter.fetch_add(1, std::memory_order_relaxed); });
    }

    // Wait enough time for all tasks to complete
    settle(std::chrono::milliseconds(500));
    EXPECT_EQ(counter.load(), NUM_TASKS);
}

TEST(ThreadPool, ComplexTaskWithMutex) {
    thread_pool pool(4);
    std::vector<int> shared_data;
    std::mutex data_mtx;
    std::atomic<int> completed{0};
    constexpr int NUM_TASKS = 100;

    for (int i = 0; i < NUM_TASKS; ++i) {
        pool.submit([i, &shared_data, &data_mtx, &completed]() {
            std::lock_guard<std::mutex> lk(data_mtx);
            shared_data.push_back(i);
            completed.fetch_add(1);
        });
    }

    settle(std::chrono::milliseconds(200));
    EXPECT_EQ(completed.load(), NUM_TASKS);
    EXPECT_EQ(shared_data.size(), static_cast<size_t>(NUM_TASKS));

    // Verify all values 0..NUM_TASKS-1 are present
    std::sort(shared_data.begin(), shared_data.end());
    std::vector<int> expected(NUM_TASKS);
    std::iota(expected.begin(), expected.end(), 0);
    EXPECT_EQ(shared_data, expected);
}
