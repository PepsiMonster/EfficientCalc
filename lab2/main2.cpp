#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #include <windows.h>
    // На некоторых SDK встречается макрос small -> char (и это ломает код, если есть переменная small).
    #ifdef small
    #undef small
    #endif
#endif

struct PartialStats {
    double sum = 0.0;      // S = Σx
    double sumsq = 0.0;    // Q = Σx^2
    std::size_t n = 0;     // N
};

struct Stats {
    double mean = 0.0;
    double var_unbiased = 0.0;
};

static double sample_mean(const std::vector<double>& x) {
    if (x.empty()) return 0.0;
    const double s = std::accumulate(x.begin(), x.end(), 0.0);
    return s / static_cast<double>(x.size());
}

static double sample_var_unbiased(const std::vector<double>& x) {
    const std::size_t n = x.size();
    if (n < 2) return 0.0;

    const double m = sample_mean(x);

    // Σ (xi - mean)^2
    const double ss = std::accumulate(
        x.begin(), x.end(), 0.0,
        [m](double acc, double v) {
            const double d = v - m;
            return acc + d * d;
        }
    );

    return ss / static_cast<double>(n - 1);
}

// Объединение блоков по суммам:
// mean = S/N
// s^2 = (Q - S^2/N) / (N-1)
static Stats combine_partials(const std::vector<PartialStats>& parts) {
    std::size_t N = 0;
    double S = 0.0;
    double Q = 0.0;

    for (const auto& p : parts) {
        N += p.n;
        S += p.sum;
        Q += p.sumsq;
    }

    Stats out;
    if (N == 0) return out;

    out.mean = S / static_cast<double>(N);

    if (N >= 2) {
        const double N_d = static_cast<double>(N);
        const double numer = Q - (S * S) / N_d;          // Q - S^2/N
        double v = numer / static_cast<double>(N - 1);

        // Из-за округлений может получиться совсем маленькое отрицательное значение.
        if (v < 0.0 && v > -1e-12) v = 0.0;

        out.var_unbiased = v;
    }

    return out;
}

static PartialStats stats_of_block(const std::vector<double>& block) {
    PartialStats ps;
    ps.n = block.size();

    ps.sum = std::accumulate(block.begin(), block.end(), 0.0);
    ps.sumsq = std::accumulate(block.begin(), block.end(), 0.0,
        [](double acc, double v) { return acc + v * v; });

    return ps;
}

static Stats compute_stats_multithread(const std::vector<std::vector<double>>& blocks) {
    const std::size_t tcount = blocks.size();
    std::vector<PartialStats> partials(tcount);
    std::vector<std::thread> threads;
    threads.reserve(tcount);

    for (std::size_t i = 0; i < tcount; ++i) {
        threads.emplace_back([&partials, &blocks, i]() {
            partials[i] = stats_of_block(blocks[i]);
        });
    }
    for (auto& th : threads) th.join();

    return combine_partials(partials);
}

static Stats compute_stats_singlethread(const std::vector<std::vector<double>>& blocks) {
    std::vector<PartialStats> partials(blocks.size());
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        partials[i] = stats_of_block(blocks[i]);
    }
    return combine_partials(partials);
}

static void generate_blocks(std::vector<std::vector<double>>& blocks,
                            std::size_t total_n,
                            std::uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> dist(0.0, 1.0);

    const std::size_t tcount = blocks.size();
    const std::size_t base = total_n / tcount;
    const std::size_t rem  = total_n % tcount;

    for (std::size_t i = 0; i < tcount; ++i) {
        const std::size_t sz = base + (i < rem ? 1 : 0);
        blocks[i].resize(sz);
        for (std::size_t j = 0; j < sz; ++j) {
            blocks[i][j] = dist(rng);
        }
    }
}

// Возвращает (mu, sigma) для измерений времени в секундах (sigma — выборочное)
static std::pair<double, double> mean_and_stddev(const std::vector<double>& v) {
    if (v.empty()) return {0.0, 0.0};

    const double mu = std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
    if (v.size() < 2) return {mu, 0.0};

    double ss = 0.0;
    for (double x : v) {
        const double d = x - mu;
        ss += d * d;
    }
    const double var = ss / static_cast<double>(v.size() - 1);
    return {mu, std::sqrt(var)};
}

static void task1_threads_sleep_and_time(std::size_t threads_override) {
    std::cout << "\n=== Задание №1: потоки + sleep + замер времени ===\n";

    unsigned int hc = std::thread::hardware_concurrency();
    if (hc == 0) hc = 4;

    const std::size_t n = (threads_override > 0) ? threads_override
                                                 : static_cast<std::size_t>(hc);

    std::cout << "std::thread::hardware_concurrency(): " << hc << "\n";
    std::cout << "Создаём потоков: " << n << "\n";
    std::cout << "Поток i спит i секунд.\n";

    const auto t0 = std::chrono::steady_clock::now();

    std::vector<std::thread> threads;
    threads.reserve(n);

    for (std::size_t i = 1; i <= n; ++i) {
        threads.emplace_back([i]() {
            std::this_thread::sleep_for(std::chrono::seconds(static_cast<int>(i)));
        });
    }
    for (auto& th : threads) th.join();

    const auto t1 = std::chrono::steady_clock::now();
    const double sec = std::chrono::duration<double>(t1 - t0).count();
    const double minutes = sec / 60.0;

    std::cout << "Время выполнения всех потоков:\n";
    std::cout << "  " << std::fixed << std::setprecision(3) << sec << " сек\n";
    std::cout << "  " << std::fixed << std::setprecision(3) << minutes << " мин\n";
}

static void task2_and_3_stats_and_benchmark(std::size_t N, int repeats) {
    std::cout << "\n=== Задание №2-3: x̄ и s^2 + потоки + замеры времени (mu±sigma) ===\n";

    // Проверка на маленькой выборке {1,2,3,4}
    {
        std::vector<double> small_sample;
        small_sample.push_back(1.0);
        small_sample.push_back(2.0);
        small_sample.push_back(3.0);
        small_sample.push_back(4.0);

        const double m = sample_mean(small_sample);
        const double v = sample_var_unbiased(small_sample);

        std::cout << "\nПроверка на маленькой выборке {1,2,3,4}:\n";
        std::cout << "  x̄ = " << m << " (ожидается 2.5)\n";
        std::cout << "  s^2 = " << v << " (ожидается ~1.6666667)\n";
    }

    std::cout << "\nБольшая выборка: n = " << N << "\n";
    std::cout << "Повторов измерений: " << repeats << "\n";

    const int thread_cases[] = {1, 2, 3, 4};

    for (int tcount : thread_cases) {
        std::vector<std::vector<double>> blocks(static_cast<std::size_t>(tcount));
        generate_blocks(blocks, N, 12345u + static_cast<std::uint32_t>(tcount));

        const Stats st = (tcount == 1) ? compute_stats_singlethread(blocks)
                                       : compute_stats_multithread(blocks);

        std::cout << "\n--- Потоков: " << tcount << " ---\n";
        std::cout << "Контрольный расчёт: x̄=" << std::setprecision(10) << st.mean
                  << ", s^2=" << std::setprecision(10) << st.var_unbiased << "\n";

        std::vector<double> times_sec;
        times_sec.reserve(static_cast<std::size_t>(repeats));

        for (int r = 0; r < repeats; ++r) {
            const auto t0 = std::chrono::steady_clock::now();

            volatile double sink = 0.0; // чтобы оптимизатор не выкинул вычисления
            const Stats s2 = (tcount == 1) ? compute_stats_singlethread(blocks)
                                           : compute_stats_multithread(blocks);
            sink += s2.mean + s2.var_unbiased;

            const auto t1 = std::chrono::steady_clock::now();
            const double sec = std::chrono::duration<double>(t1 - t0).count();
            times_sec.push_back(sec);
        }

        const auto ms = mean_and_stddev(times_sec);
        std::cout << "Время выполнения (сек): "
                  << std::fixed << std::setprecision(6)
                  << ms.first << " ± " << ms.second << "\n";
    }

    std::cout << "\nПримечание: ускорение может не расти из-за накладных расходов потоков и ограничений памяти.\n";
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    // Значения по умолчанию
    bool run1 = true;
    bool run23 = true;
    std::size_t N = 10000000; // 10^7
    int repeats = 5;
    std::size_t threads_override_for_task1 = 0; // 0 => hardware_concurrency()

    // Аргументы:
    //   --task1-only
    //   --task23-only
    //   --n 10000000
    //   --repeats 7
    //   --threads1 8
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--task1-only") { run1 = true; run23 = false; }
        else if (a == "--task23-only") { run1 = false; run23 = true; }
        else if (a == "--n" && i + 1 < argc) { N = static_cast<std::size_t>(std::stoull(argv[++i])); }
        else if (a == "--repeats" && i + 1 < argc) { repeats = std::stoi(argv[++i]); }
        else if (a == "--threads1" && i + 1 < argc) { threads_override_for_task1 = static_cast<std::size_t>(std::stoull(argv[++i])); }
    }

    std::cout << "Лабораторная работа №2: std::thread и std::chrono\n";
    std::cout << "(параметры: n=" << N << ", repeats=" << repeats << ")\n";

    if (run1) task1_threads_sleep_and_time(threads_override_for_task1);
    if (run23) task2_and_3_stats_and_benchmark(N, repeats);

    std::cout << "\nГотово.\n";
    return 0;
}
