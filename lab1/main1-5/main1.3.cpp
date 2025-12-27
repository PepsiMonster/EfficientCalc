// main1.3.cpp
// 1.3.3: <random>, биномиальное распределение, визуализация, проверка ЦПТ.
// По заданию: биномиальное распределение стремится к нормальному при n -> infinity. :contentReference[oaicite:1]{index=1}

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <string>
#include <vector>

static void print_discrete_histogram(
    const std::map<int, std::size_t>& freq,
    std::size_t max_bar_width = 60,
    const std::string& title = ""
) {
    if (!title.empty()) std::cout << title << "\n";

    std::size_t max_count = 0;
    for (const auto& [k, c] : freq) max_count = std::max(max_count, c);
    if (max_count == 0) {
        std::cout << "(empty)\n";
        return;
    }

    for (const auto& [k, c] : freq) {
        std::size_t bar = (max_count <= max_bar_width)
            ? c
            : static_cast<std::size_t>(std::llround((long double)c * max_bar_width / max_count));

        std::cout << std::setw(4) << k << " | ";
        for (std::size_t i = 0; i < bar; ++i) std::cout << '*';
        std::cout << " (" << c << ")\n";
    }
}

static void print_binned_histogram(
    const std::vector<std::size_t>& bins,
    double left, double right,
    std::size_t max_bar_width = 60,
    const std::string& title = ""
) {
    if (!title.empty()) std::cout << title << "\n";

    std::size_t max_count = 0;
    for (auto c : bins) max_count = std::max(max_count, c);
    if (max_count == 0) {
        std::cout << "(empty)\n";
        return;
    }

    const int B = static_cast<int>(bins.size());
    const double h = (right - left) / B;

    for (int i = 0; i < B; ++i) {
        const double a = left + i * h;
        const double b = a + h;

        std::size_t bar = (max_count <= max_bar_width)
            ? bins[i]
            : static_cast<std::size_t>(std::llround((long double)bins[i] * max_bar_width / max_count));

        std::cout << std::fixed << std::setprecision(2)
                  << std::setw(7) << a << " .. " << std::setw(7) << b << " | ";
        for (std::size_t j = 0; j < bar; ++j) std::cout << '*';
        std::cout << " (" << bins[i] << ")\n";
    }
}

struct Stats {
    double mean = 0.0;
    double var = 0.0;
};

static Stats mean_and_var(const std::vector<double>& xs) {
    Stats s{};
    if (xs.empty()) return s;

    long double sum = 0.0L;
    for (double x : xs) sum += x;
    const long double m = sum / xs.size();

    long double ss = 0.0L;
    for (double x : xs) {
        const long double d = x - m;
        ss += d * d;
    }
    // дисперсия "по выборке" (делим на N), чтобы сравнивать с теоретической
    s.mean = static_cast<double>(m);
    s.var = static_cast<double>(ss / xs.size());
    return s;
}

int main(int argc, char* argv[]) {
    // Можно запускать без аргументов.
    // Опционально: main1.3.exe <samples>
    std::size_t samples = 50000;
    if (argc == 2) {
        try {
            samples = static_cast<std::size_t>(std::stoull(argv[1]));
        } catch (...) {
            std::cerr << "Usage: " << argv[0] << " [samples]\n";
            return 1;
        }
        if (samples == 0) {
            std::cerr << "samples must be > 0\n";
            return 2;
        }
    }

    std::random_device rd;
    std::mt19937 gen(rd());

    const double p = 0.35;                 // вероятность успеха
    const std::vector<int> ns = {10, 30, 100, 300};  // покажем рост n

    std::cout << "Binomial(n, p), p = " << p << ", samples = " << samples << "\n\n";

    for (int n : ns) {
        std::binomial_distribution<int> dist(n, p);

        // Теория
        const double mu = n * p;
        const double sigma2 = n * p * (1.0 - p);
        const double sigma = std::sqrt(sigma2);

        // Частоты по k и стандартизованные значения z
        std::map<int, std::size_t> freq_k;

        std::vector<double> zs;
        zs.reserve(samples);

        // Чтобы гистограмма по k была компактной, выведем только значения в окне ~ [mu-4sigma, mu+4sigma]
        const int k_lo = std::max(0, static_cast<int>(std::floor(mu - 4.0 * sigma)));
        const int k_hi = std::min(n, static_cast<int>(std::ceil (mu + 4.0 * sigma)));

        for (std::size_t i = 0; i < samples; ++i) {
            const int k = dist(gen);
            if (k_lo <= k && k <= k_hi) freq_k[k]++;

            // z = (k - np)/sqrt(np(1-p))
            const double z = (sigma > 0.0) ? ((k - mu) / sigma) : 0.0;
            zs.push_back(z);
        }

        std::cout << "==== n = " << n << " ====\n";
        std::cout << "Theoretical: E[X] = np = " << mu
                  << ", Var[X] = np(1-p) = " << sigma2 << "\n";

        // Проверка ЦПТ: у z должно быть среднее ~0 и дисперсия ~1 при больших n
        const Stats st = mean_and_var(zs);
        std::cout << "Empirical for Z = (X - np)/sqrt(np(1-p)):\n";
        std::cout << "  mean(Z) ~ " << st.mean << "\n";
        std::cout << "  var(Z)  ~ " << st.var  << "\n\n";

        // Визуализация 1: дискретная гистограмма по k (в окне вокруг среднего)
        print_discrete_histogram(freq_k, 60, "Histogram of X (k in [mu-4sigma, mu+4sigma])");

        // Визуализация 2: гистограмма по z в бинах [-4,4]
        const double left = -4.0, right = 4.0;
        const int B = 24;
        std::vector<std::size_t> bins(B, 0);

        for (double z : zs) {
            if (z < left || z >= right) continue;
            int idx = static_cast<int>(std::floor((z - left) / (right - left) * B));
            if (0 <= idx && idx < B) bins[idx]++;
        }

        std::cout << "\n";
        print_binned_histogram(bins, left, right, 60, "Histogram of Z in [-4,4] (CLT check)");
        std::cout << "\n\n";
    }

    std::cout << "Tip: the CLT effect is seen by how mean(Z)->0 and var(Z)->1 as n grows.\n";
    return 0;
}
