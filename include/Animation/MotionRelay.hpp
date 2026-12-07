#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

// Opt-in foundation only: no application, transport, property or event ownership.
namespace ArtifactCore::Experimental::MotionRelay {

inline constexpr std::size_t MaxTargets = 4096;

enum class Propagation : std::uint8_t { Distance, Order };
enum class Status : std::uint8_t { Ready, InvalidInput, Defer };

struct Point2 {
    double x = 0;
    double y = 0;
};

// Additive deltas: position in composition units, rotation in degrees,
// scale in scale units (0 means unchanged, +0.1 adds ten percentage points).
struct Channels {
    double positionX = 0;
    double positionY = 0;
    double rotationDegrees = 0;
    double scaleX = 0;
    double scaleY = 0;
};

struct Settings {
    Propagation propagation = Propagation::Distance;
    Point2 origin;
    double startSeconds = 0;
    double delaySeconds = 0;
    double unitsPerSecond = 500;
    double secondsPerOrder = 0.1;
    // Per composition unit in Distance mode, per ordinal in Order mode.
    double attenuationPerUnit = 0;
    double durationSeconds = 1;
    double frequencyHz = 3;
    double dampingPerSecond = 3;
    double amount = 1;
    Channels amplitude;
};

struct Target {
    std::uint64_t id = 0;
    // Frozen, pre-relay composition-space position; never sample the output.
    Point2 position;
    // Caller-authored zero-based ordinal; equal ordinals arrive together.
    std::uint32_t order = 0;
};

struct Route {
    std::uint64_t targetId = 0;
    double arrivalSeconds = 0;
    double durationSeconds = 0;
    double frequencyHz = 0;
    double dampingPerSecond = 0;
    Channels amplitude;
};

struct PrepareResult {
    Status status = Status::InvalidInput;
    std::size_t count = 0;
};

struct Sample {
    Status status = Status::InvalidInput;
    Channels delta;
};

namespace detail {
inline bool finite(Channels value) noexcept {
    return std::isfinite(value.positionX) && std::isfinite(value.positionY) &&
           std::isfinite(value.rotationDegrees) && std::isfinite(value.scaleX) &&
           std::isfinite(value.scaleY);
}

inline Channels multiply(Channels value, double weight) noexcept {
    return {value.positionX * weight, value.positionY * weight,
            value.rotationDegrees * weight, value.scaleX * weight,
            value.scaleY * weight};
}

inline bool valid(const Settings& settings) noexcept {
    return (settings.propagation == Propagation::Distance ||
            settings.propagation == Propagation::Order) &&
           std::isfinite(settings.origin.x) && std::isfinite(settings.origin.y) &&
           std::isfinite(settings.startSeconds) &&
           std::isfinite(settings.delaySeconds) && settings.delaySeconds >= 0 &&
           std::isfinite(settings.unitsPerSecond) && settings.unitsPerSecond > 0 &&
           std::isfinite(settings.secondsPerOrder) && settings.secondsPerOrder >= 0 &&
           std::isfinite(settings.attenuationPerUnit) && settings.attenuationPerUnit >= 0 &&
           std::isfinite(settings.durationSeconds) && settings.durationSeconds > 0 &&
           std::isfinite(settings.frequencyHz) && settings.frequencyHz >= 0 &&
           std::isfinite(settings.dampingPerSecond) && settings.dampingPerSecond >= 0 &&
           std::isfinite(settings.amount) && finite(settings.amplitude);
}

inline bool valid(const Route& route) noexcept {
    // Also reject overflow / loss of the entire duration at huge absolute times.
    const double end = route.arrivalSeconds + route.durationSeconds;
    return route.targetId != 0 && std::isfinite(route.arrivalSeconds) &&
           std::isfinite(route.durationSeconds) && route.durationSeconds > 0 &&
           std::isfinite(end) && end > route.arrivalSeconds &&
           std::isfinite(route.frequencyHz) && route.frequencyHz >= 0 &&
           std::isfinite(route.dampingPerSecond) && route.dampingPerSecond >= 0 &&
           std::isfinite(route.frequencyHz * route.durationSeconds) &&
           finite(route.amplitude);
}

inline bool compile(const Settings& settings, const Target& target, Route& route) noexcept {
    if (target.id == 0 || !std::isfinite(target.position.x) ||
        !std::isfinite(target.position.y)) return false;
    const bool spatial = settings.propagation == Propagation::Distance;
    const double coordinate = spatial
        ? std::hypot(target.position.x - settings.origin.x,
                     target.position.y - settings.origin.y)
        : static_cast<double>(target.order);
    const double travel = spatial ? coordinate / settings.unitsPerSecond
                                 : coordinate * settings.secondsPerOrder;
    if (!std::isfinite(coordinate) || !std::isfinite(travel)) return false;
    // An overflowing nonnegative attenuation exponent means full attenuation.
    const double gain = settings.amount * std::exp(-settings.attenuationPerUnit * coordinate);
    route = {target.id, settings.startSeconds + settings.delaySeconds + travel,
             settings.durationSeconds, settings.frequencyHz,
             settings.dampingPerSecond, multiply(settings.amplitude, gain)};
    return valid(route);
}
} // namespace detail

// Cold path. Targets must be strictly ID-sorted (not arrival-sorted); order is
// explicit so storage order never determines choreography. Source is excluded by
// the caller. All positions share one frozen composition-space snapshot.
// Output must not alias settings/targets. No partial writes on failure/defer.
// The caller owns storage, publication, lifetime and invalidation of the routes.
inline PrepareResult prepare(const Settings& settings, std::span<const Target> targets,
                             std::span<Route> output) noexcept {
    if (!detail::valid(settings) || targets.size() > MaxTargets) return {};
    Route scratch;
    for (std::size_t i = 0; i < targets.size(); ++i) {
        if ((i != 0 && targets[i - 1].id >= targets[i].id) ||
            !detail::compile(settings, targets[i], scratch)) return {};
    }
    if (output.size() < targets.size()) return {Status::Defer};
    for (std::size_t i = 0; i < targets.size(); ++i) {
        detail::compile(settings, targets[i], output[i]);
    }
    return {Status::Ready, targets.size()};
}

// Build into private, unpublished storage. On InvalidInput, staging may contain
// a partial batch; publish only on Ready. Defer leaves staging untouched.
// Unlike prepare(), this compiles each route once and needs no second buffer.
inline PrepareResult prepareStaging(const Settings& settings, std::span<const Target> targets,
                                    std::span<Route> staging) noexcept {
    if (!detail::valid(settings) || targets.size() > MaxTargets) return {};
    if (staging.size() < targets.size()) return {Status::Defer};
    for (std::size_t i = 0; i < targets.size(); ++i) {
        Route route;
        if ((i != 0 && targets[i - 1].id >= targets[i].id) ||
            !detail::compile(settings, targets[i], route)) return {};
        staging[i] = route;
    }
    return {Status::Ready, targets.size()};
}

// Hot path: O(1), allocation-free, stateless, absolute composition seconds.
// Supports fractional frames via seconds = frame / frameRate in the caller.
// Kernel: exp(-damping*t) * sin(2*pi*frequency*t) * (1-t/duration)^2.
// The finite support has exactly zero output before arrival and at/after end.
// No frame stepping, trigger detection, automatic chaining or base mutation.
inline Sample evaluate(const Route& route, double seconds) noexcept {
    if (!detail::valid(route) || !std::isfinite(seconds)) return {};
    if (seconds <= route.arrivalSeconds ||
        seconds >= route.arrivalSeconds + route.durationSeconds) {
        return {Status::Ready, {}};
    }
    const double elapsed = seconds - route.arrivalSeconds;
    // Reduce to cycles before multiplying by 2*pi to avoid angle overflow.
    constexpr double TwoPi = 6.283185307179586476925286766559;
    const double phase = std::fmod(route.frequencyHz * elapsed, 1.0);
    const double tail = 1 - elapsed / route.durationSeconds;
    const double weight = std::exp(-route.dampingPerSecond * elapsed) *
                          std::sin(TwoPi * phase) * tail * tail;
    return {Status::Ready, detail::multiply(route.amplitude, weight)};
}

} // namespace ArtifactCore::Experimental::MotionRelay
