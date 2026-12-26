#include "ImmutableBitset.h"
#include <stdexcept> // std::invalid_argument, std::out_of_range

namespace {
    constexpr size_t BITS_PER_WORD = 64;
}

size_t ImmutableBitset::copy_allocations_ = 0;

// ==================== Реализация хранилища Storage ====================

ImmutableBitset::Storage::Storage(size_t count, bool fill_zeros)
    : words(nullptr), word_count(count), ref_count(1) {
    if (fill_zeros) {
        words = new uint64_t[word_count](); // Зануляем при создании
    } else {
        words = new uint64_t[word_count];   // Память будет сразу перезаписана
    }
}

ImmutableBitset::Storage::~Storage() {
    delete[] words;
}

// ==================== Конструкторы и Правило трёх ====================

ImmutableBitset::ImmutableBitset(size_t range_size)
    : storage_(nullptr), range_size_(range_size), tail_mask_(0) {
    if (range_size == 0) {
        throw std::invalid_argument("Размер множества должен быть больше 0");
    }

    size_t word_count = (range_size_ + BITS_PER_WORD - 1) / BITS_PER_WORD;
    storage_ = new Storage(word_count, true);

    size_t extra_bits = range_size_ % BITS_PER_WORD;
    tail_mask_ = (extra_bits == 0) ? ~0ULL : ((1ULL << extra_bits) - 1);
}

ImmutableBitset::ImmutableBitset(Storage* storage, size_t range_size, uint64_t tail_mask)
    : storage_(storage), range_size_(range_size), tail_mask_(tail_mask) {}

// Копирующий конструктор: НЕ копирует слова, только увеличивает счётчик ссылок!
ImmutableBitset::ImmutableBitset(const ImmutableBitset& other)
    : storage_(other.storage_),
      range_size_(other.range_size_),
      tail_mask_(other.tail_mask_) {
    ++storage_->ref_count;
}

// Оператор присваивания: уменьшает старый счётчик и увеличивает новый
ImmutableBitset& ImmutableBitset::operator=(const ImmutableBitset& other) {
    if (this == &other) {
        return *this;
    }

    release_storage();

    storage_ = other.storage_;
    range_size_ = other.range_size_;
    tail_mask_ = other.tail_mask_;
    ++storage_->ref_count;

    return *this;
}

ImmutableBitset::~ImmutableBitset() {
    release_storage();
}

void ImmutableBitset::release_storage() {
    if (storage_ != nullptr) {
        --storage_->ref_count;
        // Удаляем хранилище только когда на него больше никто не ссылается
        if (storage_->ref_count == 0) {
            delete storage_;
        }
        storage_ = nullptr;
    }
}

// ==================== Вспомогательные методы ====================

void ImmutableBitset::check_range(size_t value) const {
    if (value >= range_size_) {
        throw std::out_of_range("Индекс выходит за границы множества");
    }
}

void ImmutableBitset::check_same_size(const ImmutableBitset& other) const {
    if (range_size_ != other.range_size_) {
        throw std::invalid_argument("Размеры множеств не совпадают");
    }
}

size_t ImmutableBitset::ref_count() const {
    return storage_->ref_count;
}

size_t ImmutableBitset::copy_allocations() {
    return copy_allocations_;
}

void ImmutableBitset::reset_copy_allocations() {
    copy_allocations_ = 0;
}

// ==================== Неизменяемые операции add и remove ====================

ImmutableBitset ImmutableBitset::add(size_t value) const {
    check_range(value);

    // Если элемент уже есть в множестве — ничего менять не нужно, просто разделяем хранилище!
    if (contains(value)) {
        return *this;
    }

    // Создаём новое хранилище и копируем туда все слова (исходный объект не меняется!)
    Storage* new_storage = new Storage(storage_->word_count, false);
    ++copy_allocations_;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        new_storage->words[i] = storage_->words[i];
    }

    size_t word_idx = value / BITS_PER_WORD;
    size_t bit_idx = value % BITS_PER_WORD;
    new_storage->words[word_idx] |= (1ULL << bit_idx);

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}

ImmutableBitset ImmutableBitset::remove(size_t value) const {
    check_range(value);

    // Если элемента и так нет — копировать слова не нужно, возвращаем копию ссылки
    if (!contains(value)) {
        return *this;
    }

    Storage* new_storage = new Storage(storage_->word_count, false);
    ++copy_allocations_;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        new_storage->words[i] = storage_->words[i];
    }

    size_t word_idx = value / BITS_PER_WORD;
    size_t bit_idx = value % BITS_PER_WORD;
    new_storage->words[word_idx] &= ~(1ULL << bit_idx);

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}

// ==================== Операции над множествами ====================

ImmutableBitset ImmutableBitset::unite(const ImmutableBitset& other) const {
    check_same_size(other);

    // Объединение всегда создаёт новое хранилище слов
    Storage* new_storage = new Storage(storage_->word_count, false);
    ++copy_allocations_;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        new_storage->words[i] = storage_->words[i] | other.storage_->words[i];
    }

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}

ImmutableBitset ImmutableBitset::intersect(const ImmutableBitset& other) const {
    check_same_size(other);

    // Если пересекаем множество само с собой — копирование не нужно
    if (storage_ == other.storage_) {
        return *this;
    }

    Storage* new_storage = new Storage(storage_->word_count, false);
    ++copy_allocations_;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        new_storage->words[i] = storage_->words[i] & other.storage_->words[i];
    }

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}

ImmutableBitset ImmutableBitset::diff(const ImmutableBitset& other) const {
    check_same_size(other);

    Storage* new_storage = new Storage(storage_->word_count, false);
    ++copy_allocations_;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        new_storage->words[i] = storage_->words[i] & ~(other.storage_->words[i]);
    }

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}

ImmutableBitset ImmutableBitset::complement() const {
    Storage* new_storage = new Storage(storage_->word_count, false);
    ++copy_allocations_;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        new_storage->words[i] = ~(storage_->words[i]);
    }
    // Обнуляем лишние хвостовые биты последнего слова
    new_storage->words[storage_->word_count - 1] &= tail_mask_;

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}

// ==================== Проверки, поиск и отбор по предикату ====================

bool ImmutableBitset::contains(size_t value) const {
    check_range(value);
    size_t word_idx = value / BITS_PER_WORD;
    size_t bit_idx = value % BITS_PER_WORD;
    return ((storage_->words[word_idx] >> bit_idx) & 1ULL) == 1;
}

size_t ImmutableBitset::size() const {
    return range_size_;
}

size_t ImmutableBitset::count() const {
    size_t total = 0;
    for (size_t i = 0; i < storage_->word_count; ++i) {
        uint64_t w = storage_->words[i];
        if (w == 0) {
            continue;
        }
        for (size_t bit = 0; bit < BITS_PER_WORD; ++bit) {
            if (((w >> bit) & 1ULL) == 1) {
                ++total;
            }
        }
    }
    return total;
}

std::optional<size_t> ImmutableBitset::find_first() const {
    for (size_t w_idx = 0; w_idx < storage_->word_count; ++w_idx) {
        if (storage_->words[w_idx] == 0) {
            continue;
        }
        for (size_t bit = 0; bit < BITS_PER_WORD; ++bit) {
            if (((storage_->words[w_idx] >> bit) & 1ULL) == 1) {
                return w_idx * BITS_PER_WORD + bit;
            }
        }
    }
    return std::nullopt;
}

std::optional<size_t> ImmutableBitset::find_next(size_t pos) const {
    size_t next_pos = pos + 1;
    if (next_pos >= range_size_) {
        return std::nullopt;
    }

    size_t start_word = next_pos / BITS_PER_WORD;
    size_t start_bit = next_pos % BITS_PER_WORD;

    uint64_t tail = storage_->words[start_word] >> start_bit;
    if (tail != 0) {
        for (size_t offset = 0; start_bit + offset < BITS_PER_WORD; ++offset) {
            if (((tail >> offset) & 1ULL) == 1) {
                return start_word * BITS_PER_WORD + start_bit + offset;
            }
        }
    }

    for (size_t w_idx = start_word + 1; w_idx < storage_->word_count; ++w_idx) {
        if (storage_->words[w_idx] == 0) {
            continue;
        }
        for (size_t bit = 0; bit < BITS_PER_WORD; ++bit) {
            if (((storage_->words[w_idx] >> bit) & 1ULL) == 1) {
                return w_idx * BITS_PER_WORD + bit;
            }
        }
    }

    return std::nullopt;
}

ImmutableBitset ImmutableBitset::filter(const std::function<bool(size_t)>& pred) const {
    // Создаём новое пустое хранилище и заполняем его за один проход (без 1000 копирований!)
    Storage* new_storage = new Storage(storage_->word_count, true);
    ++copy_allocations_;

    for (auto pos = find_first(); pos.has_value(); pos = find_next(*pos)) {
        if (pred(*pos)) {
            size_t word_idx = *pos / BITS_PER_WORD;
            size_t bit_idx = *pos % BITS_PER_WORD;
            new_storage->words[word_idx] |= (1ULL << bit_idx);
        }
    }

    return ImmutableBitset(new_storage, range_size_, tail_mask_);
}
