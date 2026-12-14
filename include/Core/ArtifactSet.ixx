module;
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

export module Core.ArtifactSet;

import Core.ArtifactArray;
import Core.ArtifactOptional;
import Core.ArtifactUtility;

export namespace ArtifactCore {

// Self-contained hash set (chained buckets + insertion-ordered iteration).
// Default hash/equality are ArtifactHash/ArtifactEqual from
// Core.ArtifactUtility (no <functional>); supply custom functors for
// user-defined keys.
template <typename T, typename Hasher = ArtifactHash<T>,
          typename KeyEqual = ArtifactEqual<T>>
class HashSet {
public:
    HashSet() = default;
    HashSet(const HashSet& other)
        : hasher_(other.hasher_), keyEqual_(other.keyEqual_) {
        try {
            copyFrom(other);
        } catch (...) {
            clear();
            deallocateBuckets();
            throw;
        }
    }
    HashSet& operator=(const HashSet& other) {
        if (this == &other) return *this;
        HashSet tmp(other);
        swap(tmp);
        return *this;
    }
    HashSet(HashSet&& other) noexcept(
        std::is_nothrow_move_constructible_v<Hasher> &&
        std::is_nothrow_move_constructible_v<KeyEqual>)
        : buckets_(other.buckets_), bucketCount_(other.bucketCount_),
          head_(other.head_), tail_(other.tail_), size_(other.size_),
          hasher_(std::move(other.hasher_)), keyEqual_(std::move(other.keyEqual_)) {
        other.buckets_ = nullptr;
        other.bucketCount_ = 0;
        other.head_ = other.tail_ = nullptr;
        other.size_ = 0;
    }
    HashSet& operator=(HashSet&& other) noexcept(
        std::is_nothrow_move_assignable_v<Hasher> &&
        std::is_nothrow_move_assignable_v<KeyEqual>) {
        if (this == &other) return *this;
        hasher_ = std::move(other.hasher_);
        keyEqual_ = std::move(other.keyEqual_);
        clear();
        deallocateBuckets();
        buckets_ = other.buckets_;
        bucketCount_ = other.bucketCount_;
        head_ = other.head_;
        tail_ = other.tail_;
        size_ = other.size_;
        other.buckets_ = nullptr;
        other.bucketCount_ = 0;
        other.head_ = other.tail_ = nullptr;
        other.size_ = 0;
        return *this;
    }
    ~HashSet() {
        clear();
        deallocateBuckets();
    }

    // Returns true when the element was newly inserted.
    bool add(const T& item) { return addValue(item); }
    bool add(T&& item) { return addValue(std::move(item)); }

    // std::unordered_set-compatible spelling.
    bool insert(const T& item) { return add(item); }
    bool insert(T&& item) { return add(std::move(item)); }

    bool remove(const T& item) {
        if (bucketCount_ == 0) return false;
        const std::size_t hash = hasher_(item);
        const std::size_t index = bucketIndex(hash);
        Node* previous = nullptr;
        Node* node = buckets_[index];
        while (node) {
            if (node->hash == hash && keyEqual_(node->value, item)) {
                unlinkAll(node);
                if (previous) previous->nextBucket = node->nextBucket;
                else buckets_[index] = node->nextBucket;
                delete node;
                --size_;
                return true;
            }
            previous = node;
            node = node->nextBucket;
        }
        return false;
    }

    // std::unordered_set-compatible spelling.
    bool erase(const T& item) { return remove(item); }

    [[nodiscard]] bool contains(const T& item) const {
        if (bucketCount_ == 0) return false;
        return findNode(item, hasher_(item)) != nullptr;
    }

    [[nodiscard]] Optional<const T&> find(const T& item) const {
        if (bucketCount_ == 0) return Optional<const T&>(Nullopt);
        Node* node = findNode(item, hasher_(item));
        if (node) return Optional<const T&>(node->value);
        return Optional<const T&>(Nullopt);
    }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool isEmpty() const noexcept { return size_ == 0; }

    void clear() {
        Node* node = head_;
        while (node) {
            Node* next = node->nextAll;
            delete node;
            node = next;
        }
        head_ = tail_ = nullptr;
        size_ = 0;
        for (std::size_t i = 0; i < bucketCount_; ++i) buckets_[i] = nullptr;
    }

    [[nodiscard]] Array<T> values() const {
        Array<T> result;
        result.reserve(size_);
        for (Node* node = tail_; node; node = node->previousAll) {
            result.append(node->value);
        }
        return result;
    }

private:
    struct Node;
public:

    class Iterator {
    public:
        explicit Iterator(Node* node) noexcept : node_(node) {}
        Iterator& operator++() noexcept { node_ = node_ ? node_->nextAll : nullptr; return *this; }
        Iterator operator++(int) noexcept { Iterator tmp = *this; ++(*this); return tmp; }
        [[nodiscard]] const T& operator*() const noexcept { return node_->value; }
        [[nodiscard]] const T* operator->() const noexcept { return &node_->value; }
        [[nodiscard]] bool operator!=(const Iterator& other) const noexcept { return node_ != other.node_; }
        [[nodiscard]] bool operator==(const Iterator& other) const noexcept { return node_ == other.node_; }
    private:
        Node* node_;
    };

    [[nodiscard]] Iterator begin() const noexcept { return Iterator(head_); }
    [[nodiscard]] Iterator end() const noexcept { return Iterator(nullptr); }

    void swap(HashSet& other) noexcept(
        std::is_nothrow_swappable_v<Hasher> &&
        std::is_nothrow_swappable_v<KeyEqual>) {
        using std::swap;
        Node** tb = other.buckets_; other.buckets_ = buckets_; buckets_ = tb;
        const std::size_t tc = other.bucketCount_; other.bucketCount_ = bucketCount_; bucketCount_ = tc;
        Node* th = other.head_; other.head_ = head_; head_ = th;
        Node* tt = other.tail_; other.tail_ = tail_; tail_ = tt;
        const std::size_t ts = other.size_; other.size_ = size_; size_ = ts;
        swap(hasher_, other.hasher_);
        swap(keyEqual_, other.keyEqual_);
    }

private:
    struct Node {
        T value;
        std::size_t hash;
        Node* nextAll;    // newest -> oldest (iteration follows reverse-insertion)
        Node* nextBucket; // per-bucket lookup chain
        Node* previousAll; // oldest-side neighbour for unlinking
    };

    template <typename Value>
    bool addValue(Value&& item) {
        if (bucketCount_ == 0) allocateBuckets(kInitialBucketCount);
        const std::size_t hash = hasher_(item);
        if (findNode(item, hash)) return false;
        if ((size_ + 1) * 4 >= bucketCount_ * 3) {
            grow();
        }
        const std::size_t index = bucketIndex(hash);
        Node* node = new Node{std::forward<Value>(item), hash, head_, buckets_[index], nullptr};
        buckets_[index] = node;
        if (head_) head_->previousAll = node;
        head_ = node;
        if (!tail_) tail_ = node;
        ++size_;
        return true;
    }

    void allocateBuckets(const std::size_t count) {
        Node** newBuckets = new Node*[count]{};
        buckets_ = newBuckets;
        bucketCount_ = count;
    }
    void deallocateBuckets() {
        delete[] buckets_;
        buckets_ = nullptr;
        bucketCount_ = 0;
    }
    [[nodiscard]] std::size_t bucketIndex(const std::size_t hash) const noexcept {
        return hash % bucketCount_;
    }

    [[nodiscard]] Node* findNode(const T& item, const std::size_t hash) const {
        if (bucketCount_ == 0) return nullptr;
        Node* node = buckets_[bucketIndex(hash)];
        while (node) {
            if (node->hash == hash && keyEqual_(node->value, item)) return node;
            node = node->nextBucket;
        }
        return nullptr;
    }

    void unlinkAll(Node* node) {
        if (node->previousAll) node->previousAll->nextAll = node->nextAll;
        else head_ = node->nextAll;
        if (node->nextAll) node->nextAll->previousAll = node->previousAll;
        else tail_ = node->previousAll;
    }

    void grow() {
        Node** oldBuckets = buckets_;
        const std::size_t oldCount = bucketCount_;
        allocateBuckets(bucketCount_ == 0 ? kInitialBucketCount : bucketCount_ * 2);
        for (std::size_t i = 0; i < oldCount; ++i) {
            Node* node = oldBuckets[i];
            while (node) {
                Node* next = node->nextBucket;
                const std::size_t index = bucketIndex(node->hash);
                node->nextBucket = buckets_[index];
                buckets_[index] = node;
                node = next;
            }
        }
        delete[] oldBuckets;
    }

    void copyFrom(const HashSet& other) {
        if (other.size_ == 0) return;
        if (bucketCount_ < other.bucketCount_) allocateBuckets(other.bucketCount_);
        // add() inserts at the iteration head, so rebuild oldest to newest to
        // preserve the source's observable iteration order.
        for (Node* node = other.tail_; node; node = node->previousAll) {
            add(node->value);
        }
    }

    static constexpr std::size_t kInitialBucketCount = 16;

    Node** buckets_ = nullptr;
    std::size_t bucketCount_ = 0;
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;
    Hasher hasher_{};
    KeyEqual keyEqual_{};
};

// std::unordered_set replacement.
template <typename T, typename Hasher = ArtifactHash<T>,
          typename KeyEqual = ArtifactEqual<T>>
using ArtifactSet = HashSet<T, Hasher, KeyEqual>;

} // namespace ArtifactCore
