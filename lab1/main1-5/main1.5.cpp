// main1.5.cpp
// ЛР1 — задание 1.3.5
//
// Требуется: создать vector<int> с +, -, 0; удалить нули;
// затем удалить отрицательные чётные, затем положительные нечётные;
// печатать после каждого действия.
// И тем же подходом: хранить точки в vector и удалить из него те,
// которые не попадают в область (из задания 1.3.1).
//
// Подсказка из задания: использовать remove / remove_if из <algorithm>. :contentReference[oaicite:1]{index=1}

#include <algorithm>   // std::remove, std::remove_if
#include <iomanip>     // std::setw
#include <iostream>    // std::cout
#include <string>      // std::string
#include <vector>      // std::vector

// -------------------- Часть 1: vector<int> --------------------

// Красивый вывод массива целых чисел.
static void print_int_vector(const std::vector<int>& v, const std::string& title) {
    std::cout << title << " (size=" << v.size() << "): ";
    std::cout << "[ ";
    for (int x : v) std::cout << x << ' ';
    std::cout << "]\n";
}

// Универсальная функция "удалить элементы по условию" для vector<int>.
// Здесь показана ключевая идея задания: remove_if + erase.
template <class Pred>
static void erase_if(std::vector<int>& v, Pred pred) {
    // std::remove_if НЕ удаляет элементы физически.
    // Она "перетасовывает" вектор так, что все элементы, которые НЕ подходят под pred,
    // сдвигаются в начало, а "лишние" остаются в конце в неопределённом порядке.
    // Возвращаемый итератор new_end указывает на начало этого "хвоста".
    const auto new_end = std::remove_if(v.begin(), v.end(), pred);

    // v.erase(new_end, v.end()) реально уменьшает размер вектора,
    // выкидывая хвост (в котором лежат элементы, помеченные на удаление).
    v.erase(new_end, v.end());
}

// -------------------- Часть 2: vector<Point> (для переноса подхода на 1.3.1) --------------------

struct Point {
    double x = 0.0;
    double y = 0.0;
};

static void print_points(const std::vector<Point>& pts, const std::string& title) {
    std::cout << title << " (size=" << pts.size() << "):\n";
    for (std::size_t i = 0; i < pts.size(); ++i) {
        std::cout << "  [" << std::setw(2) << i << "] "
                  << "x=" << std::setw(8) << pts[i].x
                  << "  y=" << std::setw(8) << pts[i].y << "\n";
    }
}

// ВАЖНО:
// В задании 1.3.5 просят "использовать этот подход для задания 1.3.1":
// т.е. у тебя уже есть функция/лямбда area(point) -> bool.
// Ниже — заглушка, чтобы код компилировался.
// ПРОСТО ВСТАВЬ СЮДА СВОЮ ПРОВЕРКУ ОБЛАСТИ (из 1.3.1).
static bool area_from_task_1_3_1(const Point& p) {
    // TODO: замените на вашу реальную область.
    // Например:
    // return (p.x >= 0.0) && (p.y >= 0.0) && (p.x*p.x + p.y*p.y <= 1.0);

    // Сейчас: примитивная область "круг радиуса 1".
    return (p.x * p.x + p.y * p.y) <= 1.0;
}

// Удаление точек "вне области" через remove_if + erase — как требует задание. :contentReference[oaicite:2]{index=2}
static void remove_points_outside_area(std::vector<Point>& pts) {
    const auto new_end = std::remove_if(
        pts.begin(), pts.end(),
        [](const Point& p) {
            // remove_if удаляет те элементы, для которых предикат возвращает true
            // Нам нужно удалить точки, которые НЕ попадают в область:
            return !area_from_task_1_3_1(p);
        }
    );

    pts.erase(new_end, pts.end());
}

int main() {
    // ======== 1) Манипуляции с vector<int> ======== :contentReference[oaicite:3]{index=3}

    // Вектор специально сделан "разношерстным": есть +, -, 0.
    std::vector<int> a = { 5, 0, -2, 7, 0, -3, -4, 8, 0, 12, -6, 1, -1, 0, 10, -8, 9 };

    print_int_vector(a, "Initial array");

    // (Шаг 1) удалить из данного массива все нули.
    // Здесь можно использовать remove (не remove_if), так как значение фиксированное (0).
    {
        // std::remove аналогичен remove_if, только сравнивает с конкретным значением.
        const auto new_end = std::remove(a.begin(), a.end(), 0);
        a.erase(new_end, a.end());
    }
    print_int_vector(a, "After removing all zeros");

    // (Шаг 2) удалить все отрицательные чётные.
    // Отрицательное чётное: x < 0 и x % 2 == 0
    //
    // Замечание про %:
    // Для чётности условие (x % 2 == 0) корректно и для отрицательных.
    erase_if(a, [](int x) {
        return (x < 0) && (x % 2 == 0);
    });
    print_int_vector(a, "After removing negative even numbers");

    // (Шаг 3) удалить все положительные нечётные.
    // Положительное нечётное: x > 0 и x % 2 != 0
    erase_if(a, [](int x) {
        return (x > 0) && (x % 2 != 0);
    });
    print_int_vector(a, "After removing positive odd numbers");

    std::cout << "\n";

    // ======== 2) Тот же подход для задачи с точками (задание 1.3.1) ======== :contentReference[oaicite:4]{index=4}
    //
    // Идея: у нас есть vector<Point> points.
    // Мы "вырезаем" из него точки вне области через remove_if + erase.
    //
    // Ниже — демонстрация на нескольких точках. В реальном отчёте подставляй свои точки
    // (из генерации/ввода/как у тебя было в 1.3.1).

    std::vector<Point> points = {
        { 0.0, 0.0 },
        { 0.5, 0.5 },
        { 1.0, 0.0 },
        { 1.2, 0.0 },   // вне круга радиуса 1 (если стоит заглушка)
        { -0.8, 0.6 },
        { -2.0, 0.0 },  // вне круга радиуса 1 (если стоит заглушка)
        { 0.2, -0.9 },
        { 0.9, 0.5 }    // вне круга радиуса 1 (если стоит заглушка)
    };

    print_points(points, "Points BEFORE filtering by area");
    remove_points_outside_area(points);
    print_points(points, "Points AFTER filtering (outside removed)");

    return 0;
}
