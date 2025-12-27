// main1.4.cpp
// 1.3.4: текстовая гистограмма частот (map), распределение Пуассона из <random>. :contentReference[oaicite:3]{index=3}

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <string>

static void print_text_histogram_map(
    const std::map<int, std::size_t>& freq,
    std::size_t max_bar_width = 60
) {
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

        // Можно печатать только звездочки, как в примере задания,
        // но обычно полезно видеть значение k и частоту.
        std::cout << std::setw(3) << k << " | ";
        for (std::size_t i = 0; i < bar; ++i) std::cout << '*';
        std::cout << " (" << c << ")\n";
    }
}

int main(int argc, char* argv[]) {
    // Опционально: main1.4.exe <lambda> <samples>
    // Пример:     main1.4.exe 4.5 20000
    double lambda = 4.0;
    std::size_t samples = 20000;

    if (argc == 3) {
        try {
            lambda = std::stod(argv[1]);
            samples = static_cast<std::size_t>(std::stoull(argv[2]));
        } catch (...) {
            std::cerr << "Usage: " << argv[0] << " [lambda samples]\n";
            return 1;
        }
    } else if (argc != 1) {
        std::cerr << "Usage: " << argv[0] << " [lambda samples]\n";
        return 1;
    }

    if (lambda <= 0.0) {
        std::cerr << "lambda must be > 0\n";
        return 2;
    }
    if (samples == 0) {
        std::cerr << "samples must be > 0\n";
        return 3;
    }

    std::random_device rd;
    std::mt19937 gen(rd());
    std::poisson_distribution<int> dist(lambda);

    std::map<int, std::size_t> freq;
    for (std::size_t i = 0; i < samples; ++i) {
        const int x = dist(gen);
        freq[x]++;
    }

    std::cout << "Poisson(lambda=" << lambda << "), samples=" << samples << "\n";
    std::cout << "Text histogram (frequency distribution) using std::map:\n\n";
    print_text_histogram_map(freq, 60);

    return 0;
}
