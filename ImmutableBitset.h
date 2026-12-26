#ifndef IMMUTABLE_BITSET_H
#define IMMUTABLE_BITSET_H

#include <cstddef>    // size_t
#include <cstdint>    // uint64_t
#include <functional> // std::function для предиката и свёртки
#include <optional>   // std::optional (Лекция 4)

class ImmutableBitset {
public:
    // Конструктор пустого неизменяемого множества
    explicit ImmutableBitset(size_t range_size);

    // Правило трёх для управления подсчётом ссылок вручную
    ~ImmutableBitset();
    ImmutableBitset(const ImmutableBitset& other);
    ImmutableBitset& operator=(const ImmutableBitset& other);

    // Неизменяемые операции добавления и удаления (возвращают новое множество)
    ImmutableBitset add(size_t value) const;
    ImmutableBitset remove(size_t value) const;

    // Операции над двумя множествами (возвращают новое множество)
    ImmutableBitset unite(const ImmutableBitset& other) const;      // Объединение
    ImmutableBitset intersect(const ImmutableBitset& other) const;  // Пересечение
    ImmutableBitset diff(const ImmutableBitset& other) const;       // Разность (this \ other)

    // Дополнение (возвращает новое множество)
    ImmutableBitset complement() const;

    // Проверки и информация
    bool contains(size_t value) const;
    size_t count() const;
    size_t size() const;

    // Быстрый поиск установленных битов (пропускает нулевые слова)
    std::optional<size_t> find_first() const;
    std::optional<size_t> find_next(size_t pos) const;

    // Функциональные операции (Лекция 4: предикат и свёртка)
    ImmutableBitset filter(const std::function<bool(size_t)>& pred) const;

    template <typename T, typename Func>
    T fold(T init, Func func) const {
        T acc = init;
        for (auto pos = find_first(); pos.has_value(); pos = find_next(*pos)) {
            acc = func(acc, *pos);
        }
        return acc;
    }

    // Вспомогательные методы для демонстрации разделения памяти и замеров
    size_t ref_count() const;
    static size_t copy_allocations();
    static void reset_copy_allocations();

private:
    // Внутреннее хранилище слов с ручным счётчиком ссылок
    struct Storage {
        uint64_t* words;
        size_t word_count;
        size_t ref_count;

        Storage(size_t count, bool fill_zeros);
        ~Storage();
    };

    Storage* storage_;      // Указатель на разделяемое хранилище
    size_t range_size_;     // Размер диапазона
    uint64_t tail_mask_;    // Маска хвостовых битов последнего слова

    // Приватный конструктор для создания нового множества на основе готового хранилища
    ImmutableBitset(Storage* storage, size_t range_size, uint64_t tail_mask);

    void check_range(size_t value) const;
    void check_same_size(const ImmutableBitset& other) const;
    void release_storage();

    // Глобальный счётчик реальных копирований массива слов (для проверки в main)
    static size_t copy_allocations_;
};

#endif // IMMUTABLE_BITSET_H
