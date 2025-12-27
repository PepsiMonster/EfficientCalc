// Lab 4 (Tasks 1-3): Parallel PRNG + parallel Welford stats + non-uniform distributions
// C++14, MSVC-friendly. Produces CSV histograms (density + theoretical pdf/pmf).
//
// Build (MSVC): cl /utf-8 /O2 /EHsc /std:c++14 /W4 lab4.cpp
//
// Run examples:
//   lab4.exe --n 10000000 --threads 4 --out hist
//   lab4.exe --n 20000000 --threads 8 --bins 300 --normal-mu 0 --normal-sigma 1
//   lab4.exe --n 10000000 --threads 4 --exp-lambda 2 --pois-lambda 4 --weibull-k 2 --weibull-lambda 1

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
    #define NOMINMAX
    #endif
    #include <windows.h>
    #ifdef small
    #undef small
    #endif
#endif

// ------------------------------
// Seed from OS (Unix /dev/random preferred), else std::random_device
// ------------------------------
static std::uint64_t system_seed_u64() {
#if defined(__unix__) || defined(__APPLE__)
    const char* paths[] = {"/dev/random", "/dev/urandom"};
    for (const char* p : paths) {
        std::ifstream f(p, std::ios::in | std::ios::binary);
        if (!f) continue;
        std::uint64_t s = 0;
        f.read(reinterpret_cast<char*>(&s), sizeof(s));
        if (f.gcount() == static_cast<std::streamsize>(sizeof(s))) {
            if (s != 0) return s;
        }
    }
#endif
    std::random_device rd;
    std::uint64_t s = (static_cast<std::uint64_t>(rd()) << 32) ^ static_cast<std::uint64_t>(rd());
    if (s == 0) s = 0x9E3779B97F4A7C15ULL;
    return s;
}

// ------------------------------
// SplitMix64 (seed expander)
// ------------------------------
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

// ------------------------------
// Bitwise PRNG: xorshift128+
// ------------------------------
struct XorShift128Plus {
    std::uint64_t s0 = 0;
    std::uint64_t s1 = 0;

    explicit XorShift128Plus(std::uint64_t seed = 1) { reseed(seed); }

    void reseed(std::uint64_t seed) {
        if (seed == 0) seed = 1;
        SplitMix64 sm(seed);
        s0 = sm.next();
        s1 = sm.next();
        if (s0 == 0 && s1 == 0) s1 = 1;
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
};

// Convert uint64 -> double in [0,1)
static inline double u64_to_unit_double(std::uint64_t r) {
    return static_cast<double>(r >> 11) * (1.0 / 9007199254740992.0); // 2^53
}

// (0,1) open interval for log()
static inline double unit_open01(std::uint64_t r) {
    double u = u64_to_unit_double(r);
    if (u <= 0.0) u = std::numeric_limits<double>::min();
    if (u >= 1.0) u = std::nextafter(1.0, 0.0);
    return u;
}

// ------------------------------
// Online Welford stats
// ------------------------------
struct OnlineStats {
    std::uint64_t n = 0;
    double mean = 0.0;
    double M2 = 0.0;

    void push(double x) {
        ++n;
        const double delta = x - mean;
        mean += delta / static_cast<double>(n);
        const double delta2 = x - mean;
        M2 += delta * delta2;
    }

    double var_unbiased() const {
        return (n >= 2) ? (M2 / static_cast<double>(n - 1)) : 0.0;
    }
};

// Combine two Welford accumulators (Chan-Golub-LeVeque)
static OnlineStats combine_stats(const OnlineStats& a, const OnlineStats& b) {
    if (a.n == 0) return b;
    if (b.n == 0) return a;

    OnlineStats out;
    const double nA = static_cast<double>(a.n);
    const double nB = static_cast<double>(b.n);
    const double nT = nA + nB;

    const double delta = b.mean - a.mean;
    out.n = a.n + b.n;
    out.mean = a.mean + delta * (nB / nT);
    out.M2 = a.M2 + b.M2 + delta * delta * (nA * nB / nT);
    return out;
}

// ------------------------------
// Periodicity check for a small sequence (exact periodicity for small p)
// ------------------------------
static std::size_t find_exact_period(const std::vector<std::uint64_t>& v, std::size_t max_p) {
    const std::size_t n = v.size();
    if (n < 2) return 0;

    const std::size_t P = std::min(max_p, n / 2);
    for (std::size_t p = 1; p <= P; ++p) {
        bool ok = true;
        for (std::size_t i = 0; i + p < n; ++i) {
            if (v[i] != v[i + p]) { ok = false; break; }
        }
        if (ok) return p;
    }
    return 0;
}

// ------------------------------
// Thread context (PRNG + cached normal spare)
// ------------------------------
struct ThreadCtx {
    XorShift128Plus gen;
    bool has_spare = false;
    double spare = 0.0;

    explicit ThreadCtx(std::uint64_t seed) : gen(seed) {}
};

// Box–Muller (one call returns one N(0,1); caches the second)
static double normal01_box_muller(ThreadCtx& ctx) {
    if (ctx.has_spare) {
        ctx.has_spare = false;
        return ctx.spare;
    }

    const double u1 = unit_open01(ctx.gen.next_u64());
    const double u2 = unit_open01(ctx.gen.next_u64());

    const double r = std::sqrt(-2.0 * std::log(u1));
    const double theta = 2.0 * 3.1415926535897932384626433832795 * u2;

    const double z0 = r * std::cos(theta);
    const double z1 = r * std::sin(theta);

    ctx.spare = z1;
    ctx.has_spare = true;
    return z0;
}

// Exponential(lambda): X = -ln(1-U)/lambda  (here use open u in (0,1))
static double exponential_lambda(ThreadCtx& ctx, double lambda) {
    const double u = unit_open01(ctx.gen.next_u64());
    return -std::log(u) / lambda;
}

// Weibull(k, lambda_scale): X = lambda * (-ln(U))^(1/k)
static double weibull_k_lambda(ThreadCtx& ctx, double k, double lambda_scale) {
    const double u = unit_open01(ctx.gen.next_u64());
    return lambda_scale * std::pow(-std::log(u), 1.0 / k);
}

// Poisson(lambda): Knuth algorithm (good for small/moderate lambda)
static int poisson_knuth(ThreadCtx& ctx, double lambda) {
    const double L = std::exp(-lambda);
    int k = 0;
    double p = 1.0;
    do {
        ++k;
        const double u = unit_open01(ctx.gen.next_u64());
        p *= u;
    } while (p > L);
    return k - 1;
}

// ------------------------------
// Histogram helpers
// ------------------------------
static void write_csv_continuous(const std::string& path,
                                 const std::vector<std::uint64_t>& counts,
                                 std::uint64_t N,
                                 double xmin, double xmax,
                                 const std::vector<double>& pdf_vals) {
    std::ofstream out(path, std::ios::out);
    out << "x_center,density_est,pdf_theory,count\n";
    const std::size_t bins = counts.size();
    const double width = (xmax - xmin) / static_cast<double>(bins);
    for (std::size_t i = 0; i < bins; ++i) {
        const double xc = xmin + (static_cast<double>(i) + 0.5) * width;
        const double density = (N > 0) ? (static_cast<double>(counts[i]) / (static_cast<double>(N) * width)) : 0.0;
        out << std::setprecision(17) << xc << "," << density << "," << pdf_vals[i] << "," << counts[i] << "\n";
    }
}

static void write_csv_poisson(const std::string& path,
                              const std::vector<std::uint64_t>& counts,
                              std::uint64_t N,
                              const std::vector<double>& pmf_vals) {
    std::ofstream out(path, std::ios::out);
    out << "k,pmf_est,pmf_theory,count\n";
    for (std::size_t k = 0; k < counts.size(); ++k) {
        const double est = (N > 0) ? (static_cast<double>(counts[k]) / static_cast<double>(N)) : 0.0;
        out << k << "," << std::setprecision(17) << est << "," << pmf_vals[k] << "," << counts[k] << "\n";
    }
}

// ------------------------------
// Run: continuous distribution (parallel generation + stats + histogram)
// ------------------------------
template <class SamplerFn, class PdfFn>
static void run_continuous_parallel(const std::string& name,
                                    SamplerFn sampler,
                                    PdfFn pdf,
                                    std::uint64_t N,
                                    std::size_t threads,
                                    std::size_t bins,
                                    double xmin, double xmax,
                                    std::uint64_t base_seed,
                                    const std::string& out_prefix,
                                    double theo_mean,
                                    double theo_var) {
    if (threads == 0) threads = 1;
    if (bins < 10) bins = 10;

    std::vector<OnlineStats> partial_stats(threads);
    std::vector<std::vector<std::uint64_t>> partial_hists(threads, std::vector<std::uint64_t>(bins, 0));
    std::vector<std::thread> th;
    th.reserve(threads);

    const std::uint64_t base = (threads > 0) ? (N / threads) : N;
    const std::uint64_t rem  = (threads > 0) ? (N % threads) : 0;

    const auto t0 = std::chrono::steady_clock::now();

    for (std::size_t tid = 0; tid < threads; ++tid) {
        const std::uint64_t n_local = base + (tid < rem ? 1ULL : 0ULL);

        // Different seed per thread (important!)
        const std::uint64_t seed = SplitMix64(base_seed + 0x9E3779B97F4A7C15ULL * (tid + 1)).next();

        th.emplace_back([=, &partial_stats, &partial_hists, &sampler]() {
            ThreadCtx ctx(seed);
            OnlineStats st;
            auto& hist = partial_hists[tid];

            const double inv_range = (xmax > xmin) ? (1.0 / (xmax - xmin)) : 0.0;

            for (std::uint64_t i = 0; i < n_local; ++i) {
                const double x = sampler(ctx);
                st.push(x);

                // histogram
                if (x >= xmin && x < xmax) {
                    const double pos = (x - xmin) * inv_range;
                    std::size_t b = static_cast<std::size_t>(pos * static_cast<double>(bins));
                    if (b >= bins) b = bins - 1;
                    ++hist[b];
                } else if (x == xmax) {
                    ++hist[bins - 1];
                }
            }

            partial_stats[tid] = st;
        });
    }
    for (auto& t : th) t.join();

    // Reduce stats
    OnlineStats total;
    for (std::size_t i = 0; i < threads; ++i) total = combine_stats(total, partial_stats[i]);

    // Reduce histogram
    std::vector<std::uint64_t> hist(bins, 0);
    for (std::size_t tid = 0; tid < threads; ++tid) {
        for (std::size_t b = 0; b < bins; ++b) hist[b] += partial_hists[tid][b];
    }

    const auto t1 = std::chrono::steady_clock::now();
    const double sec = std::chrono::duration<double>(t1 - t0).count();

    const double mean = total.mean;
    const double varu = total.var_unbiased();

    std::cout << "\n=== " << name << " ===\n";
    std::cout << "N=" << total.n << ", threads=" << threads << ", time=" << std::fixed << std::setprecision(3) << sec << " s\n";
    std::cout << "sample mean=" << std::setprecision(12) << mean
              << ", sample var(unbiased)=" << std::setprecision(12) << varu << "\n";
    std::cout << "theory mean=" << std::setprecision(12) << theo_mean
              << ", theory var=" << std::setprecision(12) << theo_var << "\n";
    std::cout << "|mean-theory|=" << std::setprecision(12) << std::fabs(mean - theo_mean)
              << ", |var-theory|=" << std::setprecision(12) << std::fabs(varu - theo_var) << "\n";

    // Write CSV with pdf
    std::vector<double> pdf_vals(bins, 0.0);
    const double width = (xmax - xmin) / static_cast<double>(bins);
    for (std::size_t i = 0; i < bins; ++i) {
        const double xc = xmin + (static_cast<double>(i) + 0.5) * width;
        pdf_vals[i] = pdf(xc);
    }
    const std::string path = out_prefix + "_" + name + ".csv";
    write_csv_continuous(path, hist, total.n, xmin, xmax, pdf_vals);

    std::cout << "histogram csv: " << path << "\n";
}

// ------------------------------
// Run: Poisson (parallel generation + stats + integer histogram)
// ------------------------------
static void run_poisson_parallel(const std::string& name,
                                 double lambda,
                                 std::uint64_t N,
                                 std::size_t threads,
                                 std::uint64_t base_seed,
                                 const std::string& out_prefix) {
    if (threads == 0) threads = 1;

    // Choose histogram maxK so that tail is small:
    // maxK ~ lambda + 10*sqrt(lambda) + 10
    const double s = std::sqrt(std::max(0.0, lambda));
    const std::size_t maxK = static_cast<std::size_t>(std::ceil(lambda + 10.0 * s + 10.0));
    const std::size_t bins = maxK + 1;

    std::vector<OnlineStats> partial_stats(threads);
    std::vector<std::vector<std::uint64_t>> partial_hists(threads, std::vector<std::uint64_t>(bins, 0));
    std::vector<std::thread> th;
    th.reserve(threads);

    const std::uint64_t base = (threads > 0) ? (N / threads) : N;
    const std::uint64_t rem  = (threads > 0) ? (N % threads) : 0;

    const auto t0 = std::chrono::steady_clock::now();

    for (std::size_t tid = 0; tid < threads; ++tid) {
        const std::uint64_t n_local = base + (tid < rem ? 1ULL : 0ULL);
        const std::uint64_t seed = SplitMix64(base_seed + 0x9E3779B97F4A7C15ULL * (tid + 1)).next();

        th.emplace_back([=, &partial_stats, &partial_hists]() {
            ThreadCtx ctx(seed);
            OnlineStats st;
            auto& hist = partial_hists[tid];

            for (std::uint64_t i = 0; i < n_local; ++i) {
                const int k = poisson_knuth(ctx, lambda);
                st.push(static_cast<double>(k));
                if (k >= 0) {
                    const std::size_t kk = static_cast<std::size_t>(k);
                    if (kk < hist.size()) ++hist[kk];
                }
            }

            partial_stats[tid] = st;
        });
    }
    for (auto& t : th) t.join();

    // Reduce stats
    OnlineStats total;
    for (std::size_t i = 0; i < threads; ++i) total = combine_stats(total, partial_stats[i]);

    // Reduce histogram
    std::vector<std::uint64_t> hist(bins, 0);
    for (std::size_t tid = 0; tid < threads; ++tid) {
        for (std::size_t b = 0; b < bins; ++b) hist[b] += partial_hists[tid][b];
    }

    const auto t1 = std::chrono::steady_clock::now();
    const double sec = std::chrono::duration<double>(t1 - t0).count();

    // Theory: mean=lambda, var=lambda
    const double theo_mean = lambda;
    const double theo_var = lambda;

    const double mean = total.mean;
    const double varu = total.var_unbiased();

    std::cout << "\n=== " << name << " (Poisson) ===\n";
    std::cout << "lambda=" << lambda << "\n";
    std::cout << "N=" << total.n << ", threads=" << threads << ", time=" << std::fixed << std::setprecision(3) << sec << " s\n";
    std::cout << "sample mean=" << std::setprecision(12) << mean
              << ", sample var(unbiased)=" << std::setprecision(12) << varu << "\n";
    std::cout << "theory mean=" << std::setprecision(12) << theo_mean
              << ", theory var=" << std::setprecision(12) << theo_var << "\n";
    std::cout << "|mean-theory|=" << std::setprecision(12) << std::fabs(mean - theo_mean)
              << ", |var-theory|=" << std::setprecision(12) << std::fabs(varu - theo_var) << "\n";

    // Theory pmf: P(k)=e^-λ λ^k / k!
    // Compute recursively to avoid tgamma for each k:
    std::vector<double> pmf(bins, 0.0);
    pmf[0] = std::exp(-lambda);
    for (std::size_t k = 1; k < bins; ++k) {
        pmf[k] = pmf[k - 1] * (lambda / static_cast<double>(k));
    }

    const std::string path = out_prefix + "_" + name + ".csv";
    write_csv_poisson(path, hist, total.n, pmf);
    std::cout << "histogram csv: " << path << "\n";
}

// ------------------------------
// Task 1: parallel generator demo + checks (no small-period repeats)
// ------------------------------
static void task1_parallel_prng_demo(std::size_t threads, std::uint64_t base_seed) {
    if (threads == 0) threads = 1;

    std::cout << "\n=== Task 1: Parallel PRNG demo + basic periodicity checks ===\n";
    std::cout << "threads=" << threads << ", base_seed=" << base_seed << "\n";

    // 1) Single-stream small test for exact short periods
    {
        XorShift128Plus g(base_seed);
        const std::size_t M = 20000;
        std::vector<std::uint64_t> v;
        v.reserve(M);
        for (std::size_t i = 0; i < M; ++i) v.push_back(g.next_u64());

        bool has_adjacent_repeat = false;
        for (std::size_t i = 1; i < M; ++i) {
            if (v[i] == v[i - 1]) { has_adjacent_repeat = true; break; }
        }
        const std::size_t p = find_exact_period(v, 1024);

        std::cout << "single-stream: generated " << M << " numbers\n";
        std::cout << "adjacent repeats: " << (has_adjacent_repeat ? "YES" : "NO") << "\n";
        std::cout << "exact period <= 1024: " << (p ? std::to_string(p) : std::string("NOT FOUND")) << "\n";
    }

    // 2) Parallel: print first few numbers per thread + check if any two threads match first 32 numbers exactly
    const std::size_t prefix_check = 32;
    std::vector<std::vector<std::uint64_t>> prefixes(threads, std::vector<std::uint64_t>(prefix_check, 0));
    std::vector<std::thread> th;
    th.reserve(threads);

    for (std::size_t tid = 0; tid < threads; ++tid) {
        const std::uint64_t seed = SplitMix64(base_seed + 0x9E3779B97F4A7C15ULL * (tid + 1)).next();
        th.emplace_back([&, tid, seed]() {
            XorShift128Plus g(seed);
            for (std::size_t i = 0; i < prefix_check; ++i) prefixes[tid][i] = g.next_u64();
        });
    }
    for (auto& t : th) t.join();

    std::cout << "first 10 numbers per thread:\n";
    for (std::size_t tid = 0; tid < threads; ++tid) {
        std::cout << "  T" << tid << ": ";
        for (int i = 0; i < 10 && i < static_cast<int>(prefix_check); ++i) {
            std::cout << prefixes[tid][static_cast<std::size_t>(i)] << (i + 1 < 10 ? " " : "");
        }
        std::cout << "\n";
    }

    bool any_equal = false;
    for (std::size_t i = 0; i < threads; ++i) {
        for (std::size_t j = i + 1; j < threads; ++j) {
            if (prefixes[i] == prefixes[j]) {
                any_equal = true;
                std::cout << "WARNING: threads " << i << " and " << j << " produced identical prefix!\n";
            }
        }
    }
    std::cout << "identical prefixes across threads: " << (any_equal ? "YES (bad)" : "NO (ok)") << "\n";
}

// ------------------------------
// CLI parsing (simple)
// ------------------------------
struct Args {
    std::uint64_t N = 10'000'000ULL;
    std::size_t threads = 0; // 0 => hardware_concurrency
    std::size_t bins = 200;
    std::string out_prefix = "hist";

    double normal_mu = 0.0;
    double normal_sigma = 1.0;

    double exp_lambda = 1.0;
    double pois_lambda = 4.0;

    double weibull_k = 2.0;
    double weibull_lambda = 1.0;
};

static Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];

        auto take_u64 = [&](std::uint64_t& dst) {
            if (i + 1 < argc) dst = static_cast<std::uint64_t>(std::stoull(argv[++i]));
        };
        auto take_sz = [&](std::size_t& dst) {
            if (i + 1 < argc) dst = static_cast<std::size_t>(std::stoull(argv[++i]));
        };
        auto take_d = [&](double& dst) {
            if (i + 1 < argc) dst = std::stod(argv[++i]);
        };
        auto take_str = [&](std::string& dst) {
            if (i + 1 < argc) dst = argv[++i];
        };

        if (s == "--n") take_u64(a.N);
        else if (s == "--threads") take_sz(a.threads);
        else if (s == "--bins") take_sz(a.bins);
        else if (s == "--out") take_str(a.out_prefix);

        else if (s == "--normal-mu") take_d(a.normal_mu);
        else if (s == "--normal-sigma") take_d(a.normal_sigma);

        else if (s == "--exp-lambda") take_d(a.exp_lambda);
        else if (s == "--pois-lambda") take_d(a.pois_lambda);

        else if (s == "--weibull-k") take_d(a.weibull_k);
        else if (s == "--weibull-lambda") take_d(a.weibull_lambda);
    }
    if (a.normal_sigma <= 0.0) a.normal_sigma = 1.0;
    if (a.exp_lambda <= 0.0) a.exp_lambda = 1.0;
    if (a.pois_lambda <= 0.0) a.pois_lambda = 1.0;
    if (a.weibull_k <= 0.0) a.weibull_k = 2.0;
    if (a.weibull_lambda <= 0.0) a.weibull_lambda = 1.0;
    return a;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    Args args = parse_args(argc, argv);

    std::size_t threads = args.threads;
    if (threads == 0) {
        const unsigned int hc = std::thread::hardware_concurrency();
        threads = (hc == 0 ? 4 : static_cast<std::size_t>(hc));
    }

    const std::uint64_t base_seed = system_seed_u64();

    std::cout << "Lab 4: parallel PRNG + parallel Welford + distributions\n";
    std::cout << "N=" << args.N << ", threads=" << threads << ", bins=" << args.bins
              << ", out_prefix=" << args.out_prefix << "\n";
    std::cout << "base_seed=" << base_seed << "\n";

    // --------------------------
    // Task 1: parallel PRNG + checks
    // --------------------------
    task1_parallel_prng_demo(threads, base_seed);

    // --------------------------
    // Task 2: parallel Welford for uniform U(0,1) + time
    // --------------------------
    {
        auto sampler_u01 = [](ThreadCtx& ctx) -> double {
            return u64_to_unit_double(ctx.gen.next_u64());
        };
        auto pdf_u01 = [](double x) -> double {
            return (x >= 0.0 && x <= 1.0) ? 1.0 : 0.0;
        };

        const double theo_mean = 0.5;
        const double theo_var  = 1.0 / 12.0;

        // range [0,1]
        run_continuous_parallel(
            "uniform01",
            sampler_u01,
            pdf_u01,
            args.N,
            threads,
            args.bins,
            0.0, 1.0,
            base_seed + 111,
            args.out_prefix,
            theo_mean,
            theo_var
        );
    }

    // --------------------------
    // Task 3: distributions: Normal, Exponential, Poisson, Weibull
    // --------------------------

    // Normal(mu, sigma)
    {
        const double mu = args.normal_mu;
        const double sigma = args.normal_sigma;
        auto sampler_norm = [mu, sigma](ThreadCtx& ctx) -> double {
            return mu + sigma * normal01_box_muller(ctx);
        };
        auto pdf_norm = [mu, sigma](double x) -> double {
            const double z = (x - mu) / sigma;
            const double c = 1.0 / (sigma * std::sqrt(2.0 * 3.1415926535897932384626433832795));
            return c * std::exp(-0.5 * z * z);
        };

        const double theo_mean = mu;
        const double theo_var  = sigma * sigma;

        const double xmin = mu - 4.0 * sigma;
        const double xmax = mu + 4.0 * sigma;

        run_continuous_parallel(
            "normal",
            sampler_norm,
            pdf_norm,
            args.N,
            threads,
            args.bins,
            xmin, xmax,
            base_seed + 222,
            args.out_prefix,
            theo_mean,
            theo_var
        );
    }

    // Exponential(lambda)
    {
        const double lambda = args.exp_lambda;
        auto sampler_exp = [lambda](ThreadCtx& ctx) -> double {
            return exponential_lambda(ctx, lambda);
        };
        auto pdf_exp = [lambda](double x) -> double {
            return (x >= 0.0) ? (lambda * std::exp(-lambda * x)) : 0.0;
        };

        const double theo_mean = 1.0 / lambda;
        const double theo_var  = 1.0 / (lambda * lambda);

        // Range [0, q_0.999]
        const double q999 = -std::log(1.0 - 0.999) / lambda;

        run_continuous_parallel(
            "exponential",
            sampler_exp,
            pdf_exp,
            args.N,
            threads,
            args.bins,
            0.0, q999,
            base_seed + 333,
            args.out_prefix,
            theo_mean,
            theo_var
        );
    }

    // Poisson(lambda)
    run_poisson_parallel("poisson", args.pois_lambda, args.N, threads, base_seed + 444, args.out_prefix);

    // Weibull(k, lambda_scale)
    {
        const double k = args.weibull_k;
        const double lam = args.weibull_lambda;

        auto sampler_w = [k, lam](ThreadCtx& ctx) -> double {
            return weibull_k_lambda(ctx, k, lam);
        };
        auto pdf_w = [k, lam](double x) -> double {
            if (x < 0.0) return 0.0;
            const double a = (k / lam);
            const double t = std::pow(x / lam, k - 1.0);
            const double e = std::exp(-std::pow(x / lam, k));
            return a * t * e;
        };

        const double g1 = std::tgamma(1.0 + 1.0 / k);
        const double g2 = std::tgamma(1.0 + 2.0 / k);
        const double theo_mean = lam * g1;
        const double theo_var  = lam * lam * (g2 - g1 * g1);

        // Range [0, q_0.999] where q = lam * (-ln(1-p))^(1/k)
        const double q999 = lam * std::pow(-std::log(1.0 - 0.999), 1.0 / k);

        run_continuous_parallel(
            "weibull",
            sampler_w,
            pdf_w,
            args.N,
            threads,
            args.bins,
            0.0, q999,
            base_seed + 555,
            args.out_prefix,
            theo_mean,
            theo_var
        );
    }

    std::cout << "\nDone.\n";
    return 0;
}
