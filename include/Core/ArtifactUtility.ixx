module;

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <utility>

export module Core.ArtifactUtility;

export namespace ArtifactCore {

template<typename T>
constexpr std::remove_reference_t<T>&& artifactMove(T&& value) noexcept {
    return static_cast<std::remove_reference_t<T>&&>(value);
}

template<typename T>
constexpr T&& artifactForward(std::remove_reference_t<T>& value) noexcept {
    return static_cast<T&&>(value);
}

template<typename T>
constexpr T&& artifactForward(std::remove_reference_t<T>&& value) noexcept {
    static_assert(!std::is_lvalue_reference_v<T>,
                  "artifactForward must not turn an rvalue into an lvalue");
    return static_cast<T&&>(value);
}

template<typename T, typename U = T>
constexpr T artifactExchange(T& obj, U&& newValue) noexcept {
    T old = artifactMove(obj);
    obj = artifactForward<U>(newValue);
    return old;
}

template<typename T, typename U>
constexpr bool artifactCmpEqual(T t, U u) noexcept {
    static_assert(std::is_integral_v<T> && std::is_integral_v<U>, "artifactCmpEqual requires integral types");
    if constexpr (std::is_signed_v<T> == std::is_signed_v<U>) {
        return t == u;
    } else if constexpr (std::is_signed_v<T>) {
        return t >= 0 && static_cast<std::make_unsigned_t<T>>(t) == u;
    } else {
        return u >= 0 && t == static_cast<std::make_unsigned_t<U>>(u);
    }
}

template<typename T, typename U>
constexpr bool artifactCmpLess(T t, U u) noexcept {
    static_assert(std::is_integral_v<T> && std::is_integral_v<U>, "artifactCmpLess requires integral types");
    if constexpr (std::is_signed_v<T> == std::is_signed_v<U>) {
        return t < u;
    } else if constexpr (std::is_signed_v<T>) {
        return t < 0 || static_cast<std::make_unsigned_t<T>>(t) < u;
    } else {
        return u >= 0 && t < static_cast<std::make_unsigned_t<U>>(u);
    }
}

template<typename T, typename U>
constexpr bool artifactCmpGreater(T t, U u) noexcept {
    return artifactCmpLess(u, t);
}

template<typename To, typename From>
constexpr To artifactBitCast(const From& from) noexcept {
    static_assert(sizeof(To) == sizeof(From), "artifactBitCast requires equal sizes");
    static_assert(std::is_trivially_copyable_v<To>, "artifactBitCast requires trivially copyable To");
    static_assert(std::is_trivially_copyable_v<From>, "artifactBitCast requires trivially copyable From");
    To to;
    std::memcpy(&to, &from, sizeof(To));
    return to;
}

// std::pair replacement.
template <typename First, typename Second>
struct Pair {
    First first{};
    Second second{};

    constexpr Pair() = default;
    constexpr Pair(const First& f, const Second& s) : first(f), second(s) {}

    [[nodiscard]] friend constexpr bool operator==(const Pair& a, const Pair& b)
        noexcept(noexcept(a.first == b.first) && noexcept(a.second == b.second))
    {
        return a.first == b.first && a.second == b.second;
    }

    [[nodiscard]] friend constexpr bool operator!=(const Pair& a, const Pair& b)
        noexcept(noexcept(a == b))
    {
        return !(a == b);
    }
};

template <typename First, typename Second>
[[nodiscard]] constexpr Pair<std::decay_t<First>, std::decay_t<Second>>
artifactMakePair(First&& first, Second&& second) noexcept(
    std::is_nothrow_constructible_v<Pair<std::decay_t<First>, std::decay_t<Second>>, First, Second>)
{
    return Pair<std::decay_t<First>, std::decay_t<Second>>(
        artifactForward<First>(first), artifactForward<Second>(second));
}

// boost::hash_combine style seed mixer for custom ArtifactHashMap keys.
inline std::size_t artifactHashCombine(std::size_t seed,
                                       std::size_t value) noexcept {
    constexpr std::size_t kGoldenRatio = 0x9e3779b97f4a7c15ULL;
    seed ^= value + kGoldenRatio + (seed << 6) + (seed >> 2);
    return seed;
}

// splitmix64 finalizer: strong low bits, because bucket selection in
// ArtifactHashMap/HashSet is `hash % bucketCount`.
inline std::size_t artifactHashMix(std::uint64_t x) noexcept {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return static_cast<std::size_t>(x ^ (x >> 31));
}

// FNV-1a 64 over raw bytes; the empty range hashes like an empty string.
inline std::size_t artifactHashBytes(const void* data, std::size_t size) noexcept {
    std::uint64_t hash = 14695981039346656037ULL;
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ULL;
    }
    return static_cast<std::size_t>(hash);
}

// Lightweight default hash/equality for ArtifactHashMap/HashSet, replacing
// std::hash<T>/std::equal_to<T> so those containers do not drag <functional>
// into every importer. Supported key shapes: integral, enum, pointer,
// floating point, and contiguous string-like types exposing data()+size()
// or data()+length() (std::string, std::string_view, ArtifactCore::String,
// ArtifactCore::StringView, QString). Anything else needs an explicit Hasher; the
// static_assert names that requirement instead of failing inside std::hash.
// Note: byte hashing assumes equal keys have equal element bytes, which
// holds for string-like types but not for element types with padding.
template<typename T>
struct ArtifactHash {
    std::size_t operator()(const T& value) const {
        if constexpr (std::is_integral_v<T> || std::is_enum_v<T>) {
            return artifactHashMix(static_cast<std::uint64_t>(value));
        } else if constexpr (std::is_pointer_v<T>) {
            return artifactHashMix(static_cast<std::uint64_t>(
                reinterpret_cast<std::uintptr_t>(value)));
        } else if constexpr (std::is_floating_point_v<T>) {
            // -0.0 == 0.0, so both zeros must share one hash.
            if (value == T{}) return artifactHashMix(0);
            if constexpr (sizeof(T) == 8) {
                return artifactHashMix(artifactBitCast<std::uint64_t>(value));
            } else {
                return artifactHashMix(static_cast<std::uint64_t>(
                    artifactBitCast<std::uint32_t>(value)));
            }
        } else if constexpr (requires(const T& t) { t.data(); t.size(); }) {
            using Elem = std::remove_pointer_t<decltype(value.data())>;
            return artifactHashBytes(value.data(), value.size() * sizeof(Elem));
        } else if constexpr (requires(const T& t) { t.data(); t.length(); }) {
            using Elem = std::remove_pointer_t<decltype(value.data())>;
            return artifactHashBytes(value.data(), value.length() * sizeof(Elem));
        } else {
            static_assert(!std::is_same_v<T, T>,
                "ArtifactHash<T>: unsupported key type; pass an explicit Hasher "
                "to ArtifactHashMap/HashSet");
            return 0;
        }
    }
};

template<typename T>
struct ArtifactEqual {
    bool operator()(const T& lhs, const T& rhs) const { return lhs == rhs; }
};

} // namespace ArtifactCore
