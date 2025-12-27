// main1.2.cpp
// ЛР1, задание 1.3.2 (аргументы командной строки, целочисленные типы)

#include <cstdint>   // std::uint64_t, std::int32_t, ...
#include <iostream>  // std::cout, std::cerr
#include <limits>    // std::numeric_limits
#include <string>    // std::string
#include <stdexcept> // std::invalid_argument, std::out_of_range

// Строгая проверка: строка должна быть непустой и состоять только из цифр.
static bool is_strict_positive_integer(const std::string& s) {
    if (s.empty()) return false;
    // "положительное" — значит ноль не принимаем
    if (s.size() == 1 && s[0] == '0') return false;

    for (unsigned char ch : s) {
        if (ch < '0' || ch > '9') return false;
    }
    return true;
}

// Парсинг в uint64_t через stoull (C++11+). Возвращает true/false.
static bool parse_uint64(const std::string& s, std::uint64_t& out) {
    if (!is_strict_positive_integer(s)) return false;

    try {
        std::size_t pos = 0;
        unsigned long long tmp = std::stoull(s, &pos, 10);

        // pos должен дойти до конца строки
        if (pos != s.size()) return false;

        // На всякий случай (если вдруг unsigned long long шире/уже):
        if (tmp > std::numeric_limits<std::uint64_t>::max()) return false;

        out = static_cast<std::uint64_t>(tmp);
        return true;
    } catch (const std::invalid_argument&) {
        return false;
    } catch (const std::out_of_range&) {
        return false;
    }
}

template <typename T>
static void print_type_limits(const char* name) {
    // Для целых типов min/max — это именно границы диапазона (не "минимальное положительное")
    std::cout << name << ":\n";
    std::cout << "  min = " << std::numeric_limits<T>::min() << "\n";
    std::cout << "  max = " << std::numeric_limits<T>::max() << "\n";
}

template <typename T>
static bool fits_in(std::uint64_t x) {
    // x положительное, поэтому для signed достаточно x <= max
    if constexpr (std::numeric_limits<T>::is_signed) {
        using UMax = std::uint64_t;
        const UMax mx = static_cast<UMax>(std::numeric_limits<T>::max());
        return x <= mx;
    } else {
        // unsigned: x должен быть <= max
        return x <= std::numeric_limits<T>::max();
    }
}

int main(int argc, char* argv[]) {
    // Ожидаем один аргумент: число
    if (argc != 2) {
        std::cerr << "Usage:\n";
        std::cerr << "  " << (argc > 0 ? argv[0] : "main1.2") << " <positive_integer>\n";
        std::cerr << "Example:\n";
        std::cerr << "  " << (argc > 0 ? argv[0] : "main1.2") << " 18446744073709551615\n";
        return 1;
    }

    const std::string s = argv[1];

    std::uint64_t x = 0;
    if (!parse_uint64(s, x)) {
        std::cerr << "Error: input must be a POSITIVE integer that fits into uint64_t.\n";
        std::cerr << "You passed: \"" << s << "\"\n";
        std::cerr << "Max uint64_t is: " << std::numeric_limits<std::uint64_t>::max() << "\n";
        return 2;
    }

    std::cout << "Input string: " << s << "\n";
    std::cout << "As uint64_t  : " << x << "\n\n";

    // Ответ на вопрос "какое максимальное число можно передать (чтобы оно сконвертировалось в uint64_t)"
    // Это (2^64 - 1) = 18446744073709551615.
    std::cout << "Max value convertible to uint64_t = "
              << std::numeric_limits<std::uint64_t>::max()
              << "  (this equals 2^64 - 1)\n\n";

    // Пределы типов (где они определены: <limits>)
    std::cout << "Type limits (defined in <limits> via std::numeric_limits):\n";
    print_type_limits<std::int32_t>("int32_t");
    print_type_limits<std::uint32_t>("uint32_t");
    print_type_limits<std::int64_t>("int64_t");
    print_type_limits<std::uint64_t>("uint64_t");
    std::cout << "\n";

    // Проверяем, помещается ли введённое число в другие типы
    std::cout << "Does the input fit into other integer types?\n";

    std::cout << "int32_t : " << (fits_in<std::int32_t>(x) ? "YES" : "NO") << "\n";
    if (fits_in<std::int32_t>(x)) {
        std::cout << "  value = " << static_cast<std::int32_t>(x) << "\n";
    }

    std::cout << "uint32_t: " << (fits_in<std::uint32_t>(x) ? "YES" : "NO") << "\n";
    if (fits_in<std::uint32_t>(x)) {
        std::cout << "  value = " << static_cast<std::uint32_t>(x) << "\n";
    }

    std::cout << "int64_t : " << (fits_in<std::int64_t>(x) ? "YES" : "NO") << "\n";
    if (fits_in<std::int64_t>(x)) {
        std::cout << "  value = " << static_cast<std::int64_t>(x) << "\n";
    }

    std::cout << "\n";
    std::cout << "Notes:\n";
    std::cout << "  * Fixed-width types int32_t/uint32_t/int64_t/uint64_t are from <cstdint>.\n";
    std::cout << "  * Ranges are taken from <limits> (std::numeric_limits).\n";
    std::cout << "  * Passing a longer number as a string is possible, but conversion to uint64_t will fail if it's > 2^64-1.\n";

    return 0;
}
