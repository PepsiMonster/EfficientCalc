// Лабораторная работа №5 (Монте-Карло + многопоточность)
// Задача: оценить площадь части лемнискаты Бернулли вне круга радиуса a
// Область Ω: точки, которые одновременно
//  1) лежат ВНУТРИ лемнискаты
//  2) лежат ВНЕ круга радиуса a (r >= a)
// Оценка площади методом Монте-Карло с бросанием точек в две прямоугольные области
// (правая и левая части), как на рисунке задания.
//
// Компиляция (MSVC, x64 Native Tools Command Prompt):
//   cl /utf-8 /O2 /EHsc /std:c++17 /W4 main5.cpp
//
// Примеры запуска:
//   main5.exe --n 10000000 --threads 4 --repeats 5 --a 1
//   main5.exe --bench --n 20000000 --threads 8 --a 1
//   main5.exe --scatter scatter.csv --scatter-n 50000 --n 10000000 --threads 4 --a 1
//
// CSV scatter: столбцы x,y,hit (hit=1 если точка попала в Ω, иначе 0)

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
  #include <windows.h>
#endif

// -------------------------
// Быстрый PRNG: splitmix64 + xorshift128+
// -------------------------
struct SplitMix64 {
    std::uint64_t x;
    explicit SplitMix64(std::uint64_t seed) : x(seed) {}
    std::uint64_t next() {
        std::uint64_t z = (x += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
};

struct XorShift128Plus {
    std::uint64_t s0, s1;
    XorShift128Plus() : s0(0), s1(0) {}
    explicit XorShift128Plus(std::uint64_t seed) { reseed(seed); }

    void reseed(std::uint64_t seed) {
        SplitMix64 sm(seed);
        s0 = sm.next();
        s1 = sm.next();
        if ((s0 | s1) == 0) {
            s0 = 0x1234567890ABCDEFULL;
            s1 = 0x0FEDCBA098765432ULL;
        }
    }

    std::uint64_t next_u64() {
        std::uint64_t x = s0;
        const std::uint64_t y = s1;
        s0 = y;
        x ^= x << 23;
        x ^= x >> 17;
        x ^= y ^ (y >> 26);
        s1 = x;
        return x + y;
    }

    // double в [0,1)
    double next_unit() {
        const std::uint64_t r = next_u64();
        const std::uint64_t top53 = r >> 11; // 53 бита
        return static_cast<double>(top53) * (1.0 / 9007199254740992.0); // 2^53
    }
};

static std::uint64_t make_seed_u64() {
    std::random_device rd;
    std::uint64_t a = (static_cast<std::uint64_t>(rd()) << 32) ^ static_cast<std::uint64_t>(rd());
    std::uint64_t b = (static_cast<std::uint64_t>(rd()) << 32) ^ static_cast<std::uint64_t>(rd());
    return a ^ (b + 0x9E3779B97F4A7C15ULL);
}

// -------------------------
// Проверка принадлежности Ω
// Лемниската Бернулли в декартовых координатах:
//   (x^2 + y^2)^2 = 2 a^2 (x^2 - y^2)
// Внутри лемнискаты: (x^2 + y^2)^2 <= 2 a^2 (x^2 - y^2) и (x^2 - y^2) >= 0
// Вне круга радиуса a: x^2 + y^2 >= a^2
// -------------------------
static inline bool in_region(double x, double y, double a) {
    const double x2 = x * x;
    const double y2 = y * y;
    const double r2 = x2 + y2;
    const double a2 = a * a;

    if (r2 < a2) return false;     // внутри круга
    const double diff = x2 - y2;
    if (diff < 0.0) return false;  // вне лепестков

    const double r4 = r2 * r2;
    const double rhs = 2.0 * a2 * diff;
    return r4 <= rhs;
}

struct RunResult {
    double area_est = 0.0;
    std::uint64_t hits = 0;
    std::uint64_t total = 0;
    double seconds = 0.0;
};

static RunResult estimate_area_mc(double a, std::uint64_t n_total, int threads, std::uint64_t seed) {
    if (threads < 1) threads = 1;

    // Два прямоугольника (правый/левый):
    // x ∈ [a*sqrt(3)/2, a*sqrt(2)], y ∈ [-a/2, a/2]
    const double xmin = a * std::sqrt(3.0) / 2.0;
    const double xmax = a * std::sqrt(2.0);
    const double ymin = -a / 2.0;
    const double ymax =  a / 2.0;

    const double rect_area_one = (xmax - xmin) * (ymax - ymin);
    const double rect_area_total = 2.0 * rect_area_one;

    std::vector<std::thread> pool;
    pool.reserve(static_cast<std::size_t>(threads));

    std::vector<std::uint64_t> hits_per_thread(static_cast<std::size_t>(threads), 0ULL);
    std::vector<std::uint64_t> n_per_thread(static_cast<std::size_t>(threads), 0ULL);

    const std::uint64_t base = n_total / static_cast<std::uint64_t>(threads);
    const std::uint64_t rem  = n_total % static_cast<std::uint64_t>(threads);
    for (int t = 0; t < threads; ++t) {
        n_per_thread[static_cast<std::size_t>(t)] = base + (static_cast<std::uint64_t>(t) < rem ? 1ULL : 0ULL);
    }

    const auto t0 = std::chrono::steady_clock::now();

    for (int tid = 0; tid < threads; ++tid) {
        pool.emplace_back([&, tid]() {
            XorShift128Plus rng(seed ^ (0x9E3779B97F4A7C15ULL + static_cast<std::uint64_t>(tid) * 0xBF58476D1CE4E5B9ULL));
            const std::uint64_t n = n_per_thread[static_cast<std::size_t>(tid)];
            std::uint64_t local_hits = 0;

            for (std::uint64_t i = 0; i < n; ++i) {
                const bool right = (rng.next_u64() & 1ULL) != 0ULL;

                const double u = rng.next_unit();
                const double v = rng.next_unit();

                double x = xmin + u * (xmax - xmin);
                if (!right) x = -x; // левый прямоугольник
                const double y = ymin + v * (ymax - ymin);

                if (in_region(x, y, a)) ++local_hits;
            }

            hits_per_thread[static_cast<std::size_t>(tid)] = local_hits;
        });
    }

    for (auto &th : pool) th.join();

    const auto t1 = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(t1 - t0).count();

    std::uint64_t hits = 0;
    for (auto h : hits_per_thread) hits += h;

    RunResult rr;
    rr.hits = hits;
    rr.total = n_total;
    rr.seconds = seconds;

    const double p_hat = static_cast<double>(hits) / static_cast<double>(n_total);
    rr.area_est = rect_area_total * p_hat;
    return rr;
}

static void write_scatter_csv(const std::string& path, double a, std::uint64_t k_points, std::uint64_t seed) {
    const double xmin = a * std::sqrt(3.0) / 2.0;
    const double xmax = a * std::sqrt(2.0);
    const double ymin = -a / 2.0;
    const double ymax =  a / 2.0;

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        std::cerr << "Не удалось открыть файл для записи: " << path << "\n";
        return;
    }
    out << "x,y,hit\n";

    XorShift128Plus rng(seed ^ 0xD1B54A32D192ED03ULL);

    for (std::uint64_t i = 0; i < k_points; ++i) {
        const bool right = (rng.next_u64() & 1ULL) != 0ULL;
        const double u = rng.next_unit();
        const double v = rng.next_unit();

        double x = xmin + u * (xmax - xmin);
        if (!right) x = -x;
        const double y = ymin + v * (ymax - ymin);

        const int hit = in_region(x, y, a) ? 1 : 0;
        out << std::setprecision(17) << x << "," << y << "," << hit << "\n";
    }
}

static void print_help() {
    std::cout
        << "ЛР5: Монте-Карло (многопоточно) для площади части лемнискаты вне круга\n\n"
        << "Параметры:\n"
        << "  --a <double>          параметр a (по умолчанию 1)\n"
        << "  --n <uint64>          число точек (по умолчанию 10000000)\n"
        << "  --threads <int>       число потоков (по умолчанию аппаратные потоки)\n"
        << "  --repeats <int>       число повторов для замера времени (по умолчанию 5)\n"
        << "  --bench               прогнать threads=1..--threads и вывести таблицу\n"
        << "  --scatter <file.csv>  сохранить K точек для визуализации (CSV: x,y,hit)\n"
        << "  --scatter-n <uint64>  количество точек для scatter (по умолчанию 50000)\n"
        << "  --seed <uint64>       базовый seed (если не задан, берется случайный)\n"
        << "  --help                справка\n";
}

static double mean(const std::vector<double>& v) {
    double s = 0.0;
    for (double x : v) s += x;
    return v.empty() ? 0.0 : s / static_cast<double>(v.size());
}

static double stdev_sample(const std::vector<double>& v) {
    if (v.size() < 2) return 0.0;
    const double m = mean(v);
    double q = 0.0;
    for (double x : v) {
        const double d = x - m;
        q += d * d;
    }
    return std::sqrt(q / static_cast<double>(v.size() - 1));
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#endif

    double a = 1.0;
    std::uint64_t n = 10'000'000ULL;
    int threads = static_cast<int>(std::thread::hardware_concurrency());
    if (threads <= 0) threads = 4;

    int repeats = 5;
    bool bench = false;

    std::string scatter_path;
    std::uint64_t scatter_n = 50'000ULL;

    bool seed_given = false;
    std::uint64_t seed = 0;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        auto need_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "Не задано значение для " << name << "\n";
                std::exit(1);
            }
            return argv[++i];
        };

        if (arg == "--help") {
            print_help();
            return 0;
        } else if (arg == "--bench") {
            bench = true;
        } else if (arg == "--a") {
            a = std::atof(need_value("--a"));
        } else if (arg == "--n") {
            n = static_cast<std::uint64_t>(std::strtoull(need_value("--n"), nullptr, 10));
        } else if (arg == "--threads") {
            threads = std::atoi(need_value("--threads"));
            if (threads < 1) threads = 1;
        } else if (arg == "--repeats") {
            repeats = std::atoi(need_value("--repeats"));
            if (repeats < 1) repeats = 1;
        } else if (arg == "--scatter") {
            scatter_path = need_value("--scatter");
        } else if (arg == "--scatter-n") {
            scatter_n = static_cast<std::uint64_t>(std::strtoull(need_value("--scatter-n"), nullptr, 10));
        } else if (arg == "--seed") {
            seed = static_cast<std::uint64_t>(std::strtoull(need_value("--seed"), nullptr, 10));
            seed_given = true;
        } else {
            std::cerr << "Неизвестный аргумент: " << arg << "\n";
            std::cerr << "Используйте --help\n";
            return 1;
        }
    }

    if (a <= 0.0) {
        std::cerr << "Параметр a должен быть > 0\n";
        return 1;
    }
    if (n == 0) {
        std::cerr << "N должно быть > 0\n";
        return 1;
    }

    if (!seed_given) seed = make_seed_u64();

    const double pi = std::acos(-1.0);
    const double exact = a * a * (3.0 * std::sqrt(3.0) - pi) / 3.0;

    std::cout << std::fixed << std::setprecision(10);
    std::cout << "ЛР5: Монте-Карло (площадь части лемнискаты вне круга)\n";
    std::cout << "a=" << a << ", N=" << n << ", seed=" << seed << "\n";
    std::cout << "Точное значение (для проверки): " << exact << "\n\n";

    auto run_for_threads = [&](int th) {
        std::vector<double> times;
        times.reserve(static_cast<std::size_t>(repeats));

        RunResult last;
        for (int r = 0; r < repeats; ++r) {
            const std::uint64_t seed_r =
                seed ^ (0xA24BAED4963EE407ULL + static_cast<std::uint64_t>(r) * 0x9E3779B97F4A7C15ULL);
            last = estimate_area_mc(a, n, th, seed_r);
            times.push_back(last.seconds);
        }

        const double t_mean = mean(times);
        const double t_std  = stdev_sample(times);

        const double abs_err = std::abs(last.area_est - exact);
        const double rel_err = abs_err / (std::abs(exact) + 1e-300);

        std::cout << "threads=" << th
                  << " | S_est=" << last.area_est
                  << " | abs_err=" << abs_err
                  << " | rel_err=" << rel_err
                  << " | time=" << t_mean << " ± " << t_std << " s"
                  << " | hits=" << last.hits << "/" << last.total
                  << "\n";
    };

    if (bench) {
        std::cout << "Бенчмарк по потокам (repeats=" << repeats << "):\n";
        for (int th = 1; th <= threads; ++th) run_for_threads(th);
    } else {
        run_for_threads(threads);
    }

    if (!scatter_path.empty()) {
        std::cout << "\nСохраняю scatter CSV: " << scatter_path << " (K=" << scatter_n << ")\n";
        write_scatter_csv(scatter_path, a, scatter_n, seed);
        std::cout << "Готово.\n";
    }

    return 0;
}
