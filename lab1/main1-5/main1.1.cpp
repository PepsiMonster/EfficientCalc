// main1_1.cpp — ЛР1, задание №1 (STL)
// Компиляция (MSVC, x64 Native Tools Command Prompt):
//   cl /utf-8 /O2 /EHsc /std:c++17 /W4 main1_1.cpp
//
// Примеры запуска:
//   main1_1.exe --variant 1 --a 2 --n 120 --csv points_v1.csv
//   main1_1.exe --variant 2 --p 1 --q 2 --n 150 --csv points_v2.csv
//

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <utility>
#include <vector>

struct Point {
    double x{};
    double y{};
};

std::ostream& operator<<(std::ostream& os, const Point& p) {
    os << "(" << p.x << ", " << p.y << ")";
    return os;
}

// Задание №1: pure-функция split_points

template <class AreaPredicate>
std::pair<std::vector<Point>, std::vector<Point>> split_points(
    const std::vector<Point>& points,
    AreaPredicate area
) {
    std::vector<Point> inside;
    std::vector<Point> outside;
    inside.reserve(points.size());
    outside.reserve(points.size());

    for (const auto& p : points) {
        if (area(p)) inside.push_back(p);
        else outside.push_back(p);
    }
    return {inside, outside};
}


std::function<bool(const Point&)> area_variant_1(double a) {
    return [a](const Point& p) {
        if (p.x <= 0.0 || p.y <= 0.0) return false;
        return (p.x * p.y >= a * a) && (p.x + p.y <= 2.5 * a);
    };
}


std::function<bool(const Point&)> area_variant_2(double p, double q) {
    return [p, q](const Point& pt) {
        const double y2 = pt.y * pt.y;
        const double rhs1 = 2.0 * p * pt.x + p * p;
        const double rhs2 = -2.0 * q * pt.x + q * q;
        return (y2 <= rhs1) && (y2 <= rhs2);
    };
}

// ASCII-визуализация в консоли
// '*' — inside, 'o' — outside

void draw_ascii_points(
    const std::vector<Point>& points,
    const std::function<bool(const Point&)>& area,
    double xmin, double xmax,
    double ymin, double ymax,
    int width = 70,
    int height = 25
) {
    if (width < 10) width = 10;
    if (height < 5) height = 5;

    std::vector<std::string> grid(height, std::string(width, ' '));

    auto clamp_int = [](int v, int lo, int hi) {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    };

    for (const auto& p : points) {
        if (p.x < xmin || p.x > xmax || p.y < ymin || p.y > ymax) continue;

        const double nx = (p.x - xmin) / (xmax - xmin);
        const double ny = (p.y - ymin) / (ymax - ymin);

        int col = static_cast<int>(std::lround(nx * (width - 1)));
        int row = static_cast<int>(std::lround((1.0 - ny) * (height - 1))); // y вверх

        col = clamp_int(col, 0, width - 1);
        row = clamp_int(row, 0, height - 1);

        if (area(p)) {
            grid[row][col] = '*';
        } else if (grid[row][col] == ' ') {
            grid[row][col] = 'o';
        }
    }

    // рамка
    for (int c = 0; c < width; ++c) {
        grid[0][c] = '-';
        grid[height - 1][c] = '-';
    }
    for (int r = 0; r < height; ++r) {
        grid[r][0] = '|';
        grid[r][width - 1] = '|';
    }
    grid[0][0] = '+';
    grid[0][width - 1] = '+';
    grid[height - 1][0] = '+';
    grid[height - 1][width - 1] = '+';

    std::cout << "\nASCII-visualization (xmin=" << xmin << ", xmax=" << xmax
              << ", ymin=" << ymin << ", ymax=" << ymax << ")\n";
    for (const auto& line : grid) std::cout << line << "\n";
    std::cout << "Legend: '*' inside, 'o' outside\n\n";
}

// CSV для нормальной визуализации (matplotlib/excel)
void write_points_csv(
    const std::string& path,
    const std::vector<Point>& points,
    const std::function<bool(const Point&)>& area
) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        std::cerr << "Cannot open CSV file: " << path << "\n";
        return;
    }
    out << "x,y,inside\n";
    out << std::setprecision(17);
    for (const auto& p : points) {
        out << p.x << "," << p.y << "," << (area(p) ? 1 : 0) << "\n";
    }
}


// простенький парсер аргументов --key value

std::string get_arg(int argc, char** argv, const std::string& key, const std::string& def = "") {
    for (int i = 1; i + 1 < argc; ++i) {
        if (key == argv[i]) return argv[i + 1];
    }
    return def;
}

bool has_flag(int argc, char** argv, const std::string& key) {
    for (int i = 1; i < argc; ++i) {
        if (key == argv[i]) return true;
    }
    return false;
}

int main(int argc, char** argv) {
    int variant = std::stoi(get_arg(argc, argv, "--variant", "1"));
    if (variant != 1 && variant != 2) variant = 1;

    int n = std::stoi(get_arg(argc, argv, "--n", (variant == 1 ? "120" : "150")));
    if (n < 1) n = 100;

    // параметры областей
    double a = std::stod(get_arg(argc, argv, "--a", "2"));
    double p = std::stod(get_arg(argc, argv, "--p", "1"));
    double q = std::stod(get_arg(argc, argv, "--q", "2"));

    const std::string csv_path = get_arg(argc, argv, "--csv", "");

    std::mt19937 rng(std::random_device{}());

    std::function<bool(const Point&)> area;
    std::vector<Point> points;
    points.reserve(static_cast<std::size_t>(n));

    double xmin = 0, xmax = 1, ymin = 0, ymax = 1;

    if (variant == 1) {
        if (a <= 0.0) a = 2.0;
        area = area_variant_1(a);

        // берём "разумный" прямоугольник для генерации точек (чтобы было что рисовать)
        xmin = 0.0; xmax = 2.6 * a;
        ymin = 0.0; ymax = 2.6 * a;

        std::uniform_real_distribution<double> dx(xmin, xmax);
        std::uniform_real_distribution<double> dy(ymin, ymax);

        for (int i = 0; i < n; ++i) points.push_back({dx(rng), dy(rng)});

        std::cout << "Task 1, variant I: a=" << a << ", N=" << n << "\n";
    } else {
        if (p <= 0.0) p = 1.0;
        if (q <= 0.0) q = 2.0;
        area = area_variant_2(p, q);

        // bounds как в твоём коде 
        const double y_max = std::sqrt(p * q) + 0.8;
        xmin = -p / 2.0 - 0.8;
        xmax =  q / 2.0 + 0.8;
        ymin = -y_max;
        ymax =  y_max;

        std::uniform_real_distribution<double> dx(xmin, xmax);
        std::uniform_real_distribution<double> dy(ymin, ymax);

        for (int i = 0; i < n; ++i) points.push_back({dx(rng), dy(rng)});

        std::cout << "Task 1, variant II: p=" << p << ", q=" << q << ", N=" << n << "\n";
    }

    auto [inside, outside] = split_points(points, area);
    std::cout << "Inside: " << inside.size() << ", outside: " << outside.size() << "\n";

    // 1) Быстрая визуализация в консоль
    draw_ascii_points(points, area, xmin, xmax, ymin, ymax);

    // 2) “Нормальная” визуализация — CSV для matplotlib/Excel
    if (!csv_path.empty()) {
        write_points_csv(csv_path, points, area);
        std::cout << "Saved to: " << csv_path << "\n";
    }

    return 0;
}
