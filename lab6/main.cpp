#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <queue>
#include <random>
#include <string>
#include <thread>

class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : capacity_(capacity) {}

    // Положить элемент, если есть место. Если места нет — вернуть false (элемент потерян).
    bool try_push(int value) {
        {
            std::lock_guard<std::mutex> lock(m_);
            if (q_.size() >= capacity_) return false;
            q_.push(value);
        }
        cv_not_empty_.notify_one();
        return true;
    }

    // Извлечь элемент. Если пусто — ждать не дольше timeout.
    bool pop_for(int& out, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lock(m_);
        const bool ok = cv_not_empty_.wait_for(lock, timeout, [&] { return !q_.empty(); });
        if (!ok) return false;

        out = q_.front();
        q_.pop();
        return true;
    }

    bool empty() const {
        std::lock_guard<std::mutex> lock(m_);
        return q_.empty();
    }

private:
    std::size_t capacity_;
    mutable std::mutex m_;
    std::condition_variable cv_not_empty_;
    std::queue<int> q_;
};

int main() {
    // Параметры программы
    const std::size_t buffer_capacity = 10;
    const std::chrono::milliseconds producer_period(50);
    const std::chrono::milliseconds consumer_period(120);
    const std::chrono::milliseconds consumer_check_period(200);

    BoundedQueue buffer(buffer_capacity);
    std::atomic<bool> stop{false};

    std::atomic<std::size_t> produced{0}, consumed{0}, dropped{0};

    std::thread producer([&] {
        std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<int> dist(1, 100);

        while (!stop.load()) {
            int x = dist(rng);

            if (buffer.try_push(x)) {
                ++produced;
                std::cout << "[producer] -> " << x << "\n";
            } else {
                ++dropped;
                std::cout << "[producer] buffer full, DROPPED " << x << "\n";
            }

            std::this_thread::sleep_for(producer_period);
        }
        std::cout << "[producer] stopped\n";
    });

    std::thread consumer([&] {
        while (!stop.load() || !buffer.empty()) {
            int x = 0;
            if (buffer.pop_for(x, consumer_check_period)) {
                ++consumed;
                std::cout << "  [consumer] <- " << x << "\n";
                // имитация работы
                std::this_thread::sleep_for(consumer_period);
            } else {
                // “проверка с периодичностью”: данных нет, подождали timeout и снова проверим
                std::cout << "  [consumer] buffer empty (checked)\n";
            }
        }
        std::cout << "  [consumer] stopped\n";
    });

    std::cout << "Press Enter to stop...\n";
    std::string line;
    std::getline(std::cin, line);
    stop.store(true);

    producer.join();
    consumer.join();

    std::cout << "\n=== stats ===\n";
    std::cout << "produced: " << produced.load() << "\n";
    std::cout << "consumed: " << consumed.load() << "\n";
    std::cout << "dropped : " << dropped.load()  << "\n";
    return 0;
}
