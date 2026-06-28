#include <gtest/gtest.h>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <chrono>
#include <vector>
#include <tp++/thread_safe_queue.hpp>

TEST(ThreadSafeQueue, DefaultConstructIsEmpty) {
    thread_safe_queue<int> q;
    EXPECT_FALSE(q.try_pop().has_value());
}

TEST(ThreadSafeQueue, PushAndPop) {
    thread_safe_queue<int> q;
    q.push(42);
    auto val = q.pop();
    ASSERT_TRUE(val.has_value());
    EXPECT_EQ(*val, 42);
}

TEST(ThreadSafeQueue, MultiplePushPop) {
    thread_safe_queue<int> q;
    for (int i = 0; i < 100; ++i) {
        q.push(i);
    }
    for (int i = 0; i < 100; ++i) {
        auto val = q.pop();
        ASSERT_TRUE(val.has_value());
        EXPECT_EQ(*val, i);
    }
}

TEST(ThreadSafeQueue, PopReturnsNoneOnEmpty) {
    thread_safe_queue<int> q;
    EXPECT_FALSE(q.try_pop().has_value());
}

TEST(ThreadSafeQueue, CloseAndPop) {
    thread_safe_queue<int> q;
    q.push(1);
    q.push(2);
    q.close();

    // Should drain remaining items first
    auto v1 = q.pop();
    ASSERT_TRUE(v1.has_value());
    EXPECT_EQ(*v1, 1);

    auto v2 = q.pop();
    ASSERT_TRUE(v2.has_value());
    EXPECT_EQ(*v2, 2);

    // After draining, should return nullopt
    EXPECT_FALSE(q.pop().has_value());
}

TEST(ThreadSafeQueue, ConcurrentPushPop) {
    thread_safe_queue<int> q;
    constexpr int NUM_ITEMS = 1000;
    constexpr int NUM_PRODUCERS = 4;
    constexpr int NUM_CONSUMERS = 4;

    std::atomic<int> consumed{0};

    // Producers
    std::vector<std::thread> producers;
    for (int p = 0; p < NUM_PRODUCERS; ++p) {
        producers.emplace_back([&q, p, NUM_ITEMS]() {
            for (int i = 0; i < NUM_ITEMS; ++i) {
                q.push(p * NUM_ITEMS + i);
            }
        });
    }

    // Consumers
    std::vector<std::thread> consumers;
    for (int c = 0; c < NUM_CONSUMERS; ++c) {
        consumers.emplace_back([&q, &consumed, NUM_PRODUCERS, NUM_ITEMS]() {
            while (true) {
                auto val = q.pop();
                if (!val.has_value()) {
                    break;
                }
                consumed.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    for (auto &t : producers) t.join();
    q.close(); // Signal consumers to stop
    for (auto &t : consumers) t.join();

    EXPECT_EQ(consumed.load(), NUM_PRODUCERS * NUM_ITEMS);
}

TEST(ThreadSafeQueue, PopBlocksUntilPush) {
    thread_safe_queue<int> q;
    std::atomic<bool> got_value{false};
    int result = 0;

    std::thread consumer([&]() {
        auto val = q.pop();
        if (val.has_value()) {
            result = *val;
            got_value = true;
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    q.push(42);
    consumer.join();

    EXPECT_TRUE(got_value.load());
    EXPECT_EQ(result, 42);
}

TEST(ThreadSafeQueue, PopReturnsNulloptOnCloseWhenEmpty) {
    thread_safe_queue<int> q;

    std::atomic<bool> done{false};
    std::thread consumer([&]() {
        auto val = q.pop();
        if (!val.has_value()) {
            done = true;
        }
    });

    // Give the consumer time to block on pop()
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    q.close();
    consumer.join();
    EXPECT_TRUE(done.load());
}

struct SimpleData {
    int id;
    double value;

    bool operator==(const SimpleData& other) const {
        return id == other.id && value == other.value;
    }
};

TEST(ThreadSafeQueue, CustomType) {
    thread_safe_queue<SimpleData> q;
    q.push({1, 3.14});
    q.push({2, 2.71});

    auto v1 = q.pop();
    ASSERT_TRUE(v1.has_value());
    EXPECT_EQ(v1->id, 1);
    EXPECT_DOUBLE_EQ(v1->value, 3.14);

    auto v2 = q.pop();
    ASSERT_TRUE(v2.has_value());
    EXPECT_EQ(v2->id, 2);
    EXPECT_DOUBLE_EQ(v2->value, 2.71);
}
