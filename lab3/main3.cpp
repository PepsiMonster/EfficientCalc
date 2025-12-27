// Lab3 - Task #3 (only)
// Compute sample mean and unbiased sample variance for different sample sizes
// using a bitwise PRNG (xorshift128+) and online Welford algorithm (no huge arrays).

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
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

// --- read 64-bit seed from /dev/random (or /dev/urandom) if available; else random_device ---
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

// --- SplitMix64 (to expand one seed into multiple non-zero states) ---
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

// --- xorshift128+ (bitwise PRNG) ---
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

// Convert uint64 -> double in [0,1) using 53 high bits (safe normalization).
static inline double u64_to_unit_double(std::uint64_t r) {
    // Take top 53 bits and scale by 2^-53
    return static_cast<double>(r >> 11) * (1.0 / 9007199254740992.0); // 2^53
}

// --- Online Welford statistics (mean + unbiased sample variance) ---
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

static void run_for_sizes(const std::vector<std::uint64_t>& sizes) {
    const double theo_mean = 0.5;
    const double theo_var  = 1.0 / 12.0;

    std::uint64_t seed = system_seed_u64();
    XorShift128Plus gen(seed);

    std::cout << "Task 3: mean & unbiased variance for U(0,1) (normalized)\n";
    std::cout << "PRNG: xorshift128+ (bitwise), seed=" << seed << "\n";
    std::cout << "Theoretical: mean=" << std::setprecision(12) << theo_mean
              << ", var=" << std::setprecision(12) << theo_var << "\n\n";

    std::cout << std::left
              << std::setw(14) << "N"
              << std::setw(16) << "mean"
              << std::setw(16) << "var_unb"
              << std::setw(16) << "|mean-0.5|"
              << std::setw(16) << "|var-1/12|"
              << "time(s)\n";

    for (std::uint64_t N : sizes) {
        OnlineStats st;

        const auto t0 = std::chrono::steady_clock::now();
        for (std::uint64_t i = 0; i < N; ++i) {
            const std::uint64_t r = gen.next_u64();
            const double x = u64_to_unit_double(r);
            st.push(x);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double sec = std::chrono::duration<double>(t1 - t0).count();

        const double v = st.var_unbiased();
        const double em = (st.mean > theo_mean) ? (st.mean - theo_mean) : (theo_mean - st.mean);
        const double ev = (v > theo_var) ? (v - theo_var) : (theo_var - v);

        std::cout << std::left
                  << std::setw(14) << N
                  << std::setw(16) << std::setprecision(10) << st.mean
                  << std::setw(16) << std::setprecision(10) << v
                  << std::setw(16) << std::setprecision(10) << em
                  << std::setw(16) << std::setprecision(10) << ev
                  << std::fixed << std::setprecision(3) << sec << "\n";
    }
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    // Default sizes for Task 3 (matches typical "different N" + big N)
    std::vector<std::uint64_t> sizes = {
        100ULL, 1000ULL, 10000ULL, 100000ULL, 1000000ULL,
        10000000ULL, 100000000ULL, 1000000000ULL
    };

    // Optional: allow override by command line:
    //   --n 10000000          (single size)
    //   --maxpow 7            (sizes 10^2..10^maxpow)
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--n" && i + 1 < argc) {
            sizes.clear();
            sizes.push_back(static_cast<std::uint64_t>(std::stoull(argv[++i])));
        } else if (a == "--maxpow" && i + 1 < argc) {
            const int mp = std::stoi(argv[++i]);
            sizes.clear();
            std::uint64_t v = 1;
            for (int p = 0; p <= mp; ++p) {
                v *= 10;
                if (p >= 1) sizes.push_back(v); // start from 10^2
            }
        }
    }

    run_for_sizes(sizes);
    return 0;
}
