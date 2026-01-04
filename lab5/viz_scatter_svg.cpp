// viz_scatter_svg.cpp
// Компиляция (MSVC):
//   cl /utf-8 /O2 /EHsc /std:c++17 /W4 viz_scatter_svg.cpp
//
// Запуск:
//   viz_scatter_svg.exe scatter.csv scatter.svg

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct Pt {
    double x{};
    double y{};
    int hit{};
};

static bool parse_line_csv(const std::string& line, Pt& out) {
    // ожидаем: x,y,hit
    // пропускаем пустые/битые строки
    if (line.empty()) return false;

    std::string s = line;
    // заменим запятые пробелами, чтобы проще читать через stringstream
    for (char& c : s) if (c == ',') c = ' ';

    std::stringstream ss(s);
    if (!(ss >> out.x >> out.y >> out.hit)) return false;
    return true;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: viz_scatter_svg.exe <scatter.csv> <out.svg>\n";
        return 1;
    }

    const std::string in_path = argv[1];
    const std::string out_path = argv[2];

    std::ifstream in(in_path);
    if (!in) {
        std::cerr << "Cannot open input: " << in_path << "\n";
        return 1;
    }

    std::vector<Pt> pts;
    pts.reserve(60000);

    std::string line;
    // header
    std::getline(in, line);

    double xmin = 0, xmax = 0, ymin = 0, ymax = 0;
    bool first = true;

    while (std::getline(in, line)) {
        Pt p;
        if (!parse_line_csv(line, p)) continue;
        pts.push_back(p);

        if (first) {
            xmin = xmax = p.x;
            ymin = ymax = p.y;
            first = false;
        } else {
            xmin = std::min(xmin, p.x);
            xmax = std::max(xmax, p.x);
            ymin = std::min(ymin, p.y);
            ymax = std::max(ymax, p.y);
        }
    }

    if (pts.empty()) {
        std::cerr << "No points parsed.\n";
        return 1;
    }

    // небольшой отступ по краям
    const double dx = xmax - xmin;
    const double dy = ymax - ymin;
    const double pad = 0.05;
    xmin -= dx * pad; xmax += dx * pad;
    ymin -= dy * pad; ymax += dy * pad;

    // SVG canvas
    const int W = 1200;
    const int H = 900;
    const int M = 30; // margin

    auto X = [&](double x) {
        return M + (x - xmin) / (xmax - xmin) * (W - 2.0 * M);
    };
    auto Y = [&](double y) {
        // y вверх, а в SVG y вниз -> инвертируем
        return M + (ymax - y) / (ymax - ymin) * (H - 2.0 * M);
    };

    std::ofstream out(out_path, std::ios::binary);
    if (!out) {
        std::cerr << "Cannot open output: " << out_path << "\n";
        return 1;
    }

    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << W << "\" height=\"" << H << "\" "
        << "viewBox=\"0 0 " << W << " " << H << "\">\n";

    // фон
    out << "<rect x=\"0\" y=\"0\" width=\"" << W << "\" height=\"" << H
        << "\" fill=\"white\"/>\n";

    // рамка области
    out << "<rect x=\"" << M << "\" y=\"" << M << "\" width=\"" << (W - 2*M)
        << "\" height=\"" << (H - 2*M) << "\" fill=\"none\" stroke=\"black\" stroke-width=\"1\"/>\n";

    // точки: сгруппируем по hit
    out << "<g opacity=\"0.35\">\n";
    for (const auto& p : pts) {
        const double cx = X(p.x);
        const double cy = Y(p.y);
        // hit=1 и hit=0 разными цветами
        const char* color = (p.hit == 1) ? "#d62728" : "#1f77b4";
        out << "<circle cx=\"" << cx << "\" cy=\"" << cy << "\" r=\"1.2\" fill=\"" << color << "\"/>\n";
    }
    out << "</g>\n";

    // подписи
    out << "<text x=\"" << M << "\" y=\"" << (M-8) << "\" font-size=\"14\" font-family=\"Arial\">"
        << "scatter from Monte-Carlo (hit=1 / hit=0)</text>\n";

    out << "</svg>\n";

    std::cout << "Saved: " << out_path << " (points=" << pts.size() << ")\n";
    return 0;
}
