module;
#include <cstddef>
#include <cstdint>
#include <cassert>
#include <utility>
#include <type_traits>
#include <new>
#include <initializer_list>

export module Core.ArtifactArray;

import Core.ArtifactOptional;

export namespace ArtifactCore {

template <typename T>
class Array {
public:
    // --- Construction ---
    Array() = default;
    Array(std::initializer_list<T> init) { reserve(init.size()); for (const auto& v : init) append(v); }
    explicit Array(size_t size, const T& fillValue) { resize(size); fill(fillValue); }
    Array(const Array& other) { copyFrom(other); }
    Array(Array&& other) noexcept : data_(other.data_), size_(other.size_), capacity_(other.capacity_) {
        other.data_ = nullptr; other.size_ = 0; other.capacity_ = 0;
    }
    ~Array() { destroyAll(); release(); }
    Array& operator=(const Array& other) { if (this == &other) return *this; Array tmp(other); swap(tmp); return *this; }
    Array& operator=(Array&& other) noexcept {
        if (this == &other) return *this; destroyAll(); release();
        data_ = other.data_; size_ = other.size_; capacity_ = other.capacity_;
        other.data_ = nullptr; other.size_ = 0; other.capacity_ = 0;
        return *this;
    }

    // --- Append / Prepend ---
    void append(const T& v) {
        if (aliasesStorage(v)) {
            T staged(v);
            append(std::move(staged));
            return;
        }
        ensureAppendCapacity(); new (data_ + size_) T(v); ++size_;
    }
    void append(T&& v) {
        if (aliasesStorage(v)) {
            T staged(std::move(v));
            append(std::move(staged));
            return;
        }
        ensureAppendCapacity(); new (data_ + size_) T(std::move(v)); ++size_;
    }
    Array& operator<<(const T& v) { append(v); return *this; }  // stream style
    Array& operator<<(T&& v) { append(std::move(v)); return *this; }
    void prepend(const T& v) { insert(0, v); }
    void appendAll(const Array& other) {
        const size_t sourceSize = other.size_;
        for (size_t i = 0; i < sourceSize; ++i) append(other.data_[i]);
    }
    Array operator+(const Array& other) const { Array r(*this); r.appendAll(other); return r; }

    // --- Insert / Replace ---
    void insert(size_t index, const T& v) {
        if (index > size_) return;
        if (size_ == maxSize()) throw std::bad_array_new_length();
        const size_t newCapacity = capacityFor(size_ + 1);
        T staged(v);
        insertStaged(index, staged, newCapacity);
    }
    void insert(size_t index, T&& v) {
        if (index > size_) return;
        if (size_ == maxSize()) throw std::bad_array_new_length();
        const size_t newCapacity = capacityFor(size_ + 1);
        T staged(std::move(v));
        insertStaged(index, staged, newCapacity);
    }
    void replace(size_t index, const T& v) {
        if (index >= size_) return;
        T staged(v);
        if constexpr (std::is_nothrow_move_constructible_v<T>) {
            data_[index].~T();
            new (data_ + index) T(std::move(staged));
        } else {
            rebuildStorage(size_, capacity_, [&](T* newData, size_t& constructed) {
                for (size_t source = 0; source < size_; ++source) {
                    if (source == index) {
                        new (newData + constructed) T(std::move_if_noexcept(staged));
                    } else {
                        new (newData + constructed) T(std::move_if_noexcept(data_[source]));
                    }
                    ++constructed;
                }
            });
        }
    }

    // --- Safe access ---
    Optional<T&> at(size_t i) {
        if (i < size_) return Optional<T&>(data_[i]);
        return Optional<T&>(Nullopt);
    }
    Optional<const T&> at(size_t i) const {
        if (i < size_) return Optional<const T&>(data_[i]);
        return Optional<const T&>(Nullopt);
    }

    // Unchecked element access for hot loops; bounds-checked access is `at`.
    T& operator[](size_t index) noexcept { return data_[index]; }
    const T& operator[](size_t index) const noexcept { return data_[index]; }
    T value(size_t i, const T& fallback) const { return (i < size_) ? data_[i] : fallback; }
    Optional<T&> first() { return at(0); }
    Optional<T&> last() {
        if (size_ > 0) return Optional<T&>(data_[size_ - 1]);
        return Optional<T&>(Nullopt);
    }
    Optional<const T&> first() const { return at(0); }
    Optional<const T&> last() const {
        if (size_ > 0) return Optional<const T&>(data_[size_ - 1]);
        return Optional<const T&>(Nullopt);
    }

    // --- Remove ---
    void removeAt(size_t index) {
        if (index >= size_) return;
        if (index + 1 == size_) { removeLast(); return; }
        if constexpr (std::is_nothrow_move_constructible_v<T>) {
            data_[index].~T();
            for (size_t i = index + 1; i < size_; ++i) { new (data_ + i - 1) T(std::move(data_[i])); data_[i].~T(); }
            --size_;
        } else {
            rebuildStorage(size_ - 1, capacity_, [&](T* newData, size_t& constructed) {
                for (size_t source = 0; source < size_; ++source) {
                    if (source == index) continue;
                    new (newData + constructed) T(std::move_if_noexcept(data_[source]));
                    ++constructed;
                }
            });
        }
    }
    void removeFirst() { removeAt(0); }
    void removeLast() { if (size_ == 0) return; data_[size_ - 1].~T(); --size_; }
    T takeAt(size_t index) { T v(std::move(data_[index])); removeAt(index); return v; }
    T takeFirst() { return takeAt(0); }
    T takeLast() { T v(std::move(data_[size_ - 1])); removeLast(); return v; }
    void removeAll() { destroyAll(); size_ = 0; }
    void removeOne(const T& v) { auto idx = indexOf(v); if (idx >= 0) removeAt(static_cast<size_t>(idx)); }
    void removeAll(const T& v) {
        size_t w = 0;
        for (size_t r = 0; r < size_; ++r) {
            if (data_[r] == v) { data_[r].~T(); }
            else { if (w != r) { new (data_ + w) T(std::move(data_[r])); data_[r].~T(); } ++w; }
        }
        size_ = w;
    }

    // --- Search ---
    Optional<T&> find(const T& v) {
        for (size_t i = 0; i < size_; ++i) if (data_[i] == v) return Optional<T&>(data_[i]);
        return Optional<T&>(Nullopt);
    }
    int indexOf(const T& v) const {
        for (size_t i = 0; i < size_; ++i) if (data_[i] == v) return static_cast<int>(i);
        return -1;
    }
    int lastIndexOf(const T& v) const {
        for (size_t i = size_; i > 0; --i) if (data_[i - 1] == v) return static_cast<int>(i - 1);
        return -1;
    }
    bool contains(const T& v) const { return indexOf(v) >= 0; }
    int count(const T& v) const { int n = 0; for (const auto& e : *this) if (e == v) ++n; return n; }

    // --- Sub-array ---
    Array mid(size_t pos, size_t len = ~0ULL) const {
        if (pos >= size_) return Array();
        if (len > size_ - pos) len = size_ - pos;
        Array result; result.reserve(len);
        for (size_t i = 0; i < len; ++i) result.append(data_[pos + i]);
        return result;
    }
    Array left(size_t len) const { return mid(0, len); }
    Array right(size_t len) const { return len >= size_ ? *this : mid(size_ - len, len); }
    Array reversed() const { Array r; r.reserve(size_); for (size_t i = size_; i > 0; --i) r.append(data_[i - 1]); return r; }

    // --- Fill / Resize ---
    void fill(const T& v) { for (size_t i = 0; i < size_; ++i) data_[i] = v; }
    void resize(size_t n) {
        if (n < size_) { while (size_ > n) removeLast(); }
        else if (n > size_) { ensureCapacity(n); while (size_ < n) { new (data_ + size_) T(); ++size_; } }
    }
    void resize(size_t n, const T& fillValue) {
        if (n < size_) { while (size_ > n) removeLast(); }
        else if (n > size_) { ensureCapacity(n); while (size_ < n) { new (data_ + size_) T(fillValue); ++size_; } }
    }

    // --- Capacity ---
    size_t size() const { return size_; }
    size_t capacity() const { return capacity_; }
    bool isEmpty() const { return size_ == 0; }
    void reserve(size_t n) {
        if (n > maxSize()) throw std::bad_array_new_length();
        if (n <= capacity_) return;
        reallocate(n);
    }
    void squeeze() { if (size_ < capacity_) reallocate(size_); }

    // --- Comparison ---
    bool operator==(const Array& other) const {
        if (size_ != other.size_) return false;
        for (size_t i = 0; i < size_; ++i) if (!(data_[i] == other.data_[i])) return false;
        return true;
    }
    bool operator!=(const Array& other) const { return !(*this == other); }
    bool startsWith(const Array& prefix) const {
        if (prefix.size_ > size_) return false;
        for (size_t i = 0; i < prefix.size_; ++i) if (!(data_[i] == prefix.data_[i])) return false;
        return true;
    }
    bool endsWith(const Array& suffix) const {
        if (suffix.size_ > size_) return false;
        size_t off = size_ - suffix.size_;
        for (size_t i = 0; i < suffix.size_; ++i) if (!(data_[off + i] == suffix.data_[i])) return false;
        return true;
    }

    // --- Low-level access (use carefully) ---
    T* data() { return data_; }
    const T* data() const { return data_; }
    const T* constData() const { return data_; }

    // --- Iteration ---
    T* begin() { return data_; }
    T* end() { return size_ == 0 ? data_ : data_ + size_; }
    const T* begin() const { return data_; }
    const T* end() const { return size_ == 0 ? data_ : data_ + size_; }
    const T* constBegin() const { return data_; }
    const T* constEnd() const { return size_ == 0 ? data_ : data_ + size_; }

    void swap(Array& o) noexcept {
        T* td = o.data_; o.data_ = data_; data_ = td;
        size_t ts = o.size_; o.size_ = size_; size_ = ts;
        size_t tc = o.capacity_; o.capacity_ = capacity_; capacity_ = tc;
    }

private:
    T* data_ = nullptr;
    size_t size_ = 0;
    size_t capacity_ = 0;

    static constexpr size_t maxSize() noexcept {
        return static_cast<size_t>(-1) / sizeof(T);
    }

    static T* allocateStorage(size_t capacity) {
        if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            return static_cast<T*>(::operator new(capacity * sizeof(T), std::align_val_t{alignof(T)}));
        } else {
            return static_cast<T*>(::operator new(capacity * sizeof(T)));
        }
    }

    static void deallocateStorage(T* storage) noexcept {
        if constexpr (alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__) {
            ::operator delete(storage, std::align_val_t{alignof(T)});
        } else {
            ::operator delete(storage);
        }
    }

    bool aliasesStorage(const T& value) const noexcept {
        if (size_ == 0) return false;
        const std::uintptr_t source = reinterpret_cast<std::uintptr_t>(&value);
        const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(data_);
        const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(data_ + size_);
        return source >= begin && source < end;
    }

    size_t capacityFor(size_t required) const {
        if (required > maxSize()) throw std::bad_array_new_length();
        if (required <= capacity_) return capacity_;
        size_t newCapacity = capacity_ == 0
            ? 4
            : (capacity_ > maxSize() / 2 ? maxSize() : capacity_ * 2);
        if (newCapacity < required) newCapacity = required;
        return newCapacity;
    }

    template <typename Builder>
    void rebuildStorage(size_t newSize, size_t newCapacity, Builder&& builder) {
        T* newData = newCapacity == 0 ? nullptr : allocateStorage(newCapacity);
        size_t constructed = 0;
        try {
            builder(newData, constructed);
        } catch (...) {
            while (constructed > 0) newData[--constructed].~T();
            if (newData) deallocateStorage(newData);
            throw;
        }

        destroyAll();
        if (data_) deallocateStorage(data_);
        data_ = newData;
        size_ = newSize;
        capacity_ = newCapacity;
    }

    void insertStaged(size_t index, T& staged, size_t newCapacity) {
        if constexpr (std::is_nothrow_move_constructible_v<T>) {
            if (newCapacity > capacity_) reserve(newCapacity);
            for (size_t i = size_; i > index; --i) {
                new (data_ + i) T(std::move(data_[i - 1]));
                data_[i - 1].~T();
            }
            new (data_ + index) T(std::move(staged));
            ++size_;
        } else {
            rebuildStorage(size_ + 1, newCapacity, [&](T* newData, size_t& constructed) {
                for (size_t source = 0; source < index; ++source) {
                    new (newData + constructed) T(std::move_if_noexcept(data_[source]));
                    ++constructed;
                }
                new (newData + constructed) T(std::move_if_noexcept(staged));
                ++constructed;
                for (size_t source = index; source < size_; ++source) {
                    new (newData + constructed) T(std::move_if_noexcept(data_[source]));
                    ++constructed;
                }
            });
        }
    }

    void reallocate(size_t newCapacity) {
        if (newCapacity == 0) {
            release();
            return;
        }

        T* newData = allocateStorage(newCapacity);
        size_t constructed = 0;
        try {
            for (; constructed < size_; ++constructed) {
                new (newData + constructed) T(std::move_if_noexcept(data_[constructed]));
            }
        } catch (...) {
            while (constructed > 0) newData[--constructed].~T();
            deallocateStorage(newData);
            throw;
        }

        destroyAll();
        if (data_) deallocateStorage(data_);
        data_ = newData;
        capacity_ = newCapacity;
    }

    void copyFrom(const Array& o) {
        if (o.size_ == 0) return;
        reserve(o.size_);
        try {
            for (; size_ < o.size_; ++size_) new (data_ + size_) T(o.data_[size_]);
        } catch (...) {
            destroyAll();
            release();
            throw;
        }
    }
    void ensureCapacity(size_t n) {
        if (n <= capacity_) return;
        reserve(capacityFor(n));
    }
    void ensureAppendCapacity() {
        if (size_ == maxSize()) throw std::bad_array_new_length();
        ensureCapacity(size_ + 1);
    }
    void destroyAll() { for (size_t i = 0; i < size_; ++i) data_[i].~T(); }
    void release() { if (data_) deallocateStorage(data_); data_ = nullptr; capacity_ = 0; }
};

template <typename T>
using ArtifactArray = Array<T>;

// std::array replacement — fixed capacity, aggregate, constexpr-friendly.
template <typename T, std::size_t N>
struct StaticArray {
    T elements[N]{};

    constexpr T* begin() noexcept { return elements; }
    constexpr T* end() noexcept { return elements + N; }
    constexpr const T* begin() const noexcept { return elements; }
    constexpr const T* end() const noexcept { return elements + N; }
    static constexpr std::size_t size() noexcept { return N; }
    static constexpr bool isEmpty() noexcept { return N == 0; }

    constexpr T& operator[](std::size_t index) noexcept { return elements[index]; }
    constexpr const T& operator[](std::size_t index) const noexcept { return elements[index]; }

    constexpr void fill(const T& value) {
        for (auto& element : elements) element = value;
    }
};

template <typename T>
struct StaticArray<T, 0> {
    constexpr T* begin() noexcept { return nullptr; }
    constexpr T* end() noexcept { return nullptr; }
    constexpr const T* begin() const noexcept { return nullptr; }
    constexpr const T* end() const noexcept { return nullptr; }
    static constexpr std::size_t size() noexcept { return 0; }
    static constexpr bool isEmpty() noexcept { return true; }

    constexpr T& operator[](std::size_t) noexcept {
        assert(false && "StaticArray<T, 0> has no elements");
        return *static_cast<T*>(nullptr);
    }
    constexpr const T& operator[](std::size_t) const noexcept {
        assert(false && "StaticArray<T, 0> has no elements");
        return *static_cast<const T*>(nullptr);
    }

    constexpr void fill(const T&) noexcept {}
};

template <typename T, std::size_t N>
using ArtifactStaticArray = StaticArray<T, N>;

} // namespace ArtifactCore
