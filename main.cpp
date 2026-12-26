#include "ImmutableBitset.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

// Печать множества через find_first / find_next
void print_set(const char* label, const ImmutableBitset& s) {
    std::cout << label << " (элементов: " << s.count() << "): { ";
    for (auto pos = s.find_first(); pos.has_value(); pos = s.find_next(*pos)) {
        std::cout << *pos << " ";
    }
    std::cout << "}\n";
}

// Простая изменяемая версия для честного замера разницы (Пункт 5 задания)
class MutableBitsetSimple {
public:
    explicit MutableBitsetSimple(size_t range_size)
        : words_((range_size + 63) / 64, 0) {}

    void add(size_t value) {
        words_[value / 64] |= (1ULL << (value % 64));
    }

private:
    std::vector<uint64_t> words_;
};

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#endif

    // 1. Проверка неизменяемости и разделения памяти (ref_count)
    ImmutableBitset s0(70); // Пустое множество (не кратно 64)
    ImmutableBitset s1 = s0.add(0).add(10).add(69); // Цепочка добавлений

    std::cout << "1. Проверка неизменяемости:\n";
    print_set("   Исходное s0 (осталось пустым)", s0);
    print_set("   Новое s1 (после цепочки add)", s1);

    // Копирование НЕ копирует слова, а увеличивает счётчик ссылок
    ImmutableBitset s1_copy1 = s1;
    ImmutableBitset s1_copy2 = s1;
    std::cout << "   Число ссылок на хранилище s1 после 2 копий: " << s1.ref_count()
              << " (ожидалось 3)\n";

    // Повторное добавление уже существующего числа 10 не создаёт копию
    ImmutableBitset::reset_copy_allocations();
    ImmutableBitset s1_same = s1.add(10);
    std::cout << "   Добавление уже существующего числа 10: копирований слов = "
              << ImmutableBitset::copy_allocations() << " (ожидалось 0)\n";

    // Удаление элемента создаёт новое множество, s1 не меняется
    ImmutableBitset s2 = s1.remove(10).remove(50); // 50 и так не было
    print_set("   После s1.remove(10).remove(50) -> s2", s2);
    print_set("   Оригинал s1 не изменился", s1);

    // 2. Операции над множествами: unite, intersect, diff, complement
    ImmutableBitset b = ImmutableBitset(70).add(10).add(20).add(69);
    print_set("2. Множество B", b);
    print_set("   Объединение (s1 | B)", s1.unite(b));
    print_set("   Пересечение (s1 & B)", s1.intersect(b));
    print_set("   Разность (s1 \\ B)", s1.diff(b));

    ImmutableBitset comp = s1.complement();
    std::cout << "   Дополнение s1: элементов = " << comp.count() << " (ожидалось 67)\n";

    // 3. Функциональные операции: filter (отбор по предикату) и fold (свёртка)
    ImmutableBitset nums = ImmutableBitset(30).add(2).add(5).add(8).add(11).add(14);
    // Отбираем только чётные числа с помощью лямбда-функции (Лекция 4)
    ImmutableBitset evens = nums.filter([](size_t x) { return x % 2 == 0; });
    print_set("3. Отбор чётных чисел (filter)", evens);

    // Свёртка (fold): считаем сумму всех элементов множества evens
    size_t sum = evens.fold<size_t>(0, [](size_t acc, size_t x) { return acc + x; });
    std::cout << "   Сумма элементов через fold: " << sum << " (2 + 8 + 14 = 24)\n";

    // 4. Обработка краевых ошибок
    std::cout << "4. Проверка выхода за границу:\n";
    try {
        auto bad = s1.add(70);
    } catch (const std::out_of_range& e) {
        std::cout << "   Поймано исключение: " << e.what() << "\n";
    }

    // 5. Замер 1000 последовательных добавлений на диапазоне в 1 000 000 элементов
    std::cout << "\n5. Замер 1000 последовательных добавлений (диапазон 1 000 000):\n";
    constexpr size_t BIG_RANGE = 1000000;
    constexpr size_t STEPS = 1000;

    ImmutableBitset::reset_copy_allocations();
    auto t1_start = std::chrono::steady_clock::now();
    ImmutableBitset imm_big(BIG_RANGE);
    for (size_t i = 0; i < STEPS; ++i) {
        imm_big = imm_big.add(i * 100);
    }
    auto t1_end = std::chrono::steady_clock::now();
    auto imm_us = std::chrono::duration_cast<std::chrono::microseconds>(t1_end - t1_start).count();

    auto t2_start = std::chrono::steady_clock::now();
    MutableBitsetSimple mut_big(BIG_RANGE);
    for (size_t i = 0; i < STEPS; ++i) {
        mut_big.add(i * 100);
    }
    auto t2_end = std::chrono::steady_clock::now();
    auto mut_us = std::chrono::duration_cast<std::chrono::microseconds>(t2_end - t2_start).count();

    std::cout << "   Неизменяемая версия: " << imm_us << " мкс (выполнено копирований массива: "
              << ImmutableBitset::copy_allocations() << ")\n";
    std::cout << "   Изменяемая версия:   " << mut_us << " мкс (изменение на месте)\n";

    return 0;
}
