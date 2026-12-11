module;
#include <QString>
#include <QPointF>
#include <QRectF>
#include <cstddef>
#include <cstdint>
#include <limits>

#include <vector>
#include <map>
#include <set>
#include <algorithm>
#include <cmath>

#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <unordered_map>
#include <set>
#include <unordered_set>
#include <memory>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <array>
#include <mutex>
#include <thread>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <any>
#include <atomic>
#include <condition_variable>
#include <queue>
#include <deque>
#include <list>
#include <tuple>
#include <numeric>
#include <regex>
#include <random>
module Core.Mask.RotoMask;

import Container.NamedVector;
import Container.Debug;
import Core.Parallel;

namespace ArtifactCore {

namespace {

bool isFiniteAnimValue(const QPointF& value) {
    return std::isfinite(value.x()) && std::isfinite(value.y());
}

bool isFiniteAnimValue(float value) {
    return std::isfinite(value);
}

QPointF finitePointOrZero(const QPointF& point) {
    return QPointF(std::isfinite(point.x()) ? point.x() : 0.0,
                   std::isfinite(point.y()) ? point.y() : 0.0);
}

} // namespace

// ============================================================================
// 内部データ構造
// ============================================================================

/// 時間付きキーフレーム値
template<typename T>
struct KeyframeValue {
    double time;
    T value;
    RotoMask::Interpolation interpolation = RotoMask::Interpolation::Bezier;
    
    bool operator<(const KeyframeValue& other) const {
        return time < other.time;
    }
};

/// アニメーション対応プロパティ
template<typename T>
class AnimatedValue {
public:
    void setDefaultInterpolation(RotoMask::Interpolation interpolation) {
        defaultInterpolation_ = interpolation;
    }

    void setValue(const T& val, double time) {
        if (!std::isfinite(time) || !isFiniteAnimValue(val)) {
            return;
        }
        // 既存のキーフレームを探す
        for (auto& kf : keyframes_) {
            if (std::abs(kf.time - time) < 0.0001) {
                kf.value = val;
                return;
            }
        }
        // 新しいキーフレームを追加
        keyframes_.push_back({time, val, defaultInterpolation_});
        std::sort(keyframes_.begin(), keyframes_.end());
    }
    
    T valueAt(double time) const {
        if (keyframes_.empty()) return defaultValue_;
        if (keyframes_.size() == 1) return keyframes_[0].value;
        
        // 境界外
        if (time <= keyframes_.front().time) return keyframes_.front().value;
        if (time >= keyframes_.back().time) return keyframes_.back().value;
        
        // 補間
        for (size_t i = 0; i < keyframes_.size() - 1; ++i) {
            if (time >= keyframes_[i].time && time <= keyframes_[i + 1].time) {
                double t = (time - keyframes_[i].time) / 
                          (keyframes_[i + 1].time - keyframes_[i].time);
                
                switch (keyframes_[i].interpolation) {
                    case RotoMask::Interpolation::Step:
                        return keyframes_[i].value;
                    case RotoMask::Interpolation::Linear:
                        return interpolateLinear(keyframes_[i].value, keyframes_[i + 1].value, t);
                    case RotoMask::Interpolation::Bezier:
                    default:
                        return interpolateLinear(keyframes_[i].value, keyframes_[i + 1].value, t);
                }
            }
        }
        return keyframes_.back().value;
    }
    
    bool hasKeyframes() const { return !keyframes_.empty(); }
    bool isAnimated() const { return keyframes_.size() > 1; }
    
    std::vector<double> keyframeTimes() const {
        NamedVector<double> times;
        for (const auto& kf : keyframes_) {
            times.push_back(kf.time);
        }
        return times.toStdVector();
    }
    
    void setDefaultValue(const T& val) { defaultValue_ = val; }
    const T& defaultValue() const { return defaultValue_; }
    
    void setInterpolation(double time, RotoMask::Interpolation interp) {
        for (auto& kf : keyframes_) {
            if (std::abs(kf.time - time) < 0.0001) {
                kf.interpolation = interp;
                return;
            }
        }
    }

    bool removeKeyframe(double time) {
        const auto oldSize = keyframes_.size();
        keyframes_.erase(std::remove_if(keyframes_.begin(), keyframes_.end(),
            [time](const auto& keyframe) {
                return std::abs(keyframe.time - time) < 0.0001;
            }), keyframes_.end());
        return oldSize != keyframes_.size();
    }

    void copyShiftedFrom(const AnimatedValue& source, double timeOffset) {
        defaultValue_ = source.defaultValue_;
        defaultInterpolation_ = source.defaultInterpolation_;
        keyframes_.clear();
        keyframes_.reserve(source.keyframes_.size());
        for (const auto& keyframe : source.keyframes_) {
            keyframes_.push_back({keyframe.time + timeOffset, keyframe.value,
                                  keyframe.interpolation});
        }
    }
    
private:
    T defaultValue_{};
    RotoMask::Interpolation defaultInterpolation_ = RotoMask::Interpolation::Bezier;
    std::vector<KeyframeValue<T>> keyframes_;
    
    T interpolateLinear(const T& a, const T& b, double t) const {
        return a + (b - a) * t;
    }
};

/// 頂点データ
struct VertexData {
    int id;
    AnimatedValue<QPointF> position;
    AnimatedValue<QPointF> inTangent;
    AnimatedValue<QPointF> outTangent;
    RotoMask::Interpolation interpolation = RotoMask::Interpolation::Bezier;
    /// パス順序キー（ID採番順とは独立にセグメント挿入を可能にする）
    double orderKey = 0.0;
};

// ============================================================================
// RotoMask::Impl
// ============================================================================

class RotoMask::Impl {
public:
    std::map<int, VertexData> vertices;
    int nextVertexID = 1;
    double nextOrderKey = 1.0;

    /// パス順序（orderKey順、同順ならID順）で頂点ペアへのポインタを返す
    /// （読み取り経路で VertexData 全体をコピーしない）
    std::vector<const std::pair<const int, VertexData>*> verticesInPathOrder() const {
        std::vector<const std::pair<const int, VertexData>*> sorted;
        sorted.reserve(vertices.size());
        for (const auto& pair : vertices) {
            sorted.push_back(&pair);
        }
        std::sort(sorted.begin(), sorted.end(),
                  [](const std::pair<const int, VertexData>* a,
                     const std::pair<const int, VertexData>* b) {
                      if (a->second.orderKey != b->second.orderKey) {
                          return a->second.orderKey < b->second.orderKey;
                      }
                      return a->first < b->first;
                  });
        return sorted;
    }

    /// 全頂点の順序キーを 1, 2, 3... に振り直す（挿入精度の枯渇時）
    void renumberOrderKeys() {
        const auto ordered = verticesInPathOrder();
        double key = 1.0;
        for (const auto* pair : ordered) {
            vertices[pair->first].orderKey = key;
            key += 1.0;
        }
        nextOrderKey = key;
    }
    
    bool closed = true;
    bool inverted = false;
    QString name;
    RotoMaskMode mode = RotoMaskMode::Add;
    
    AnimatedValue<float> opacity;
    AnimatedValue<float> feather;
    AnimatedValue<float> expansion;
    
    Impl() {
        opacity.setDefaultValue(1.0f);
        feather.setDefaultValue(0.0f);
        expansion.setDefaultValue(0.0f);
    }
    
    // ベジェ曲線の評価
    static QPointF cubicBezier(const QPointF& p0, const QPointF& p1,
                               const QPointF& p2, const QPointF& p3, float t) {
        float u = 1.0f - t;
        float tt = t * t;
        float uu = u * u;
        float uuu = uu * u;
        float ttt = tt * t;
        return uuu * p0 + 3.0f * uu * t * p1 + 3.0f * u * tt * p2 + ttt * p3;
    }
    
    // パスからポリゴン生成
    std::vector<QPointF> toPolygon(const std::vector<RotoVertex>& verts, int subdivisions = 16) const {
        NamedVector<QPointF> poly;
        const int n = static_cast<int>(verts.size());
        if (n < 2) {
            for (const auto& v : verts) poly.push_back(v.position);
            return poly.toStdVector();
        }
        
        int segments = closed ? n : n - 1;
        for (int i = 0; i < segments; ++i) {
            const auto& v0 = verts[i];
            const auto& v1 = verts[(i + 1) % n];
            QPointF cp0 = v0.position + v0.outTangent;
            QPointF cp1 = v1.position + v1.inTangent;
            for (int s = 0; s < subdivisions; ++s) {
                float t = static_cast<float>(s) / static_cast<float>(subdivisions);
                poly.push_back(cubicBezier(v0.position, cp0, cp1, v1.position, t));
            }
        }
        if (!closed && n > 0) {
            poly.push_back(verts.back().position);
        }
        return poly.toStdVector();
    }
};

// ============================================================================
// RotoMask 実装
// ============================================================================

RotoMask::RotoMask() : impl_(new Impl()) {}

RotoMask::~RotoMask() { delete impl_; }

RotoMask::RotoMask(const RotoMask& other) : impl_(new Impl()) {
    if (other.impl_) {
        *impl_ = *other.impl_;
    }
}

RotoMask& RotoMask::operator=(const RotoMask& other) {
    if (this != &other) {
        delete impl_;
        impl_ = new Impl();
        if (other.impl_) {
            *impl_ = *other.impl_;
        }
    }
    return *this;
}

// ムーブ元を空の有効なマスクとして残し、ムーブ後の利用でもクラッシュしない
RotoMask::RotoMask(RotoMask&& other) noexcept : impl_(other.impl_) {
    other.impl_ = new Impl();
}

RotoMask& RotoMask::operator=(RotoMask&& other) noexcept {
    if (this != &other) {
        delete impl_;
        impl_ = other.impl_;
        other.impl_ = new Impl();
    }
    return *this;
}

// ========================================
// 頂点操作
// ========================================

RotoMask::VertexID RotoMask::addVertex(const QPointF& position) {
    return addVertex(position, QPointF(0, 0), QPointF(0, 0));
}

RotoMask::VertexID RotoMask::addVertex(const QPointF& position,
                                        const QPointF& inTangent,
                                        const QPointF& outTangent) {
    VertexData vd;
    vd.id = impl_->nextVertexID++;
    vd.orderKey = impl_->nextOrderKey++;
    vd.position.setDefaultValue(finitePointOrZero(position));
    vd.inTangent.setDefaultValue(finitePointOrZero(inTangent));
    vd.outTangent.setDefaultValue(finitePointOrZero(outTangent));
    impl_->vertices[vd.id] = vd;
    return vd.id;
}

RotoMask::VertexID RotoMask::insertVertexAfter(VertexID afterId, const QPointF& position) {
    return insertVertexAfter(afterId, position, QPointF(0, 0), QPointF(0, 0));
}

RotoMask::VertexID RotoMask::insertVertexAfter(VertexID afterId, const QPointF& position,
                                               const QPointF& inTangent,
                                               const QPointF& outTangent) {
    VertexData vd;
    vd.id = impl_->nextVertexID++;
    vd.position.setDefaultValue(finitePointOrZero(position));
    vd.inTangent.setDefaultValue(finitePointOrZero(inTangent));
    vd.outTangent.setDefaultValue(finitePointOrZero(outTangent));

    const auto ordered = impl_->verticesInPathOrder();
    int afterIndex = -1;
    for (int i = 0; i < static_cast<int>(ordered.size()); ++i) {
        if (ordered[static_cast<std::size_t>(i)]->first == afterId) {
            afterIndex = i;
        }
    }

    double key = 0.0;
    if (afterIndex < 0 || afterIndex == static_cast<int>(ordered.size()) - 1) {
        const double lastKey = ordered.empty() ? 0.0 : ordered.back()->second.orderKey;
        key = std::max(impl_->nextOrderKey, lastKey + 1.0);
        impl_->nextOrderKey = key + 1.0;
    } else {
        const std::size_t index = static_cast<std::size_t>(afterIndex);
        const double lo = ordered[index]->second.orderKey;
        const double hi = ordered[index + 1]->second.orderKey;
        key = (lo + hi) * 0.5;
        if (!(key > lo && key < hi)) {
            impl_->renumberOrderKeys();
            key = static_cast<double>(afterIndex) + 1.5;
        }
    }
    vd.orderKey = key;
    const VertexID id = vd.id;
    impl_->vertices.emplace(id, std::move(vd));
    return id;
}

void RotoMask::removeVertex(VertexID id) {
    impl_->vertices.erase(id);
}

void RotoMask::clearVertices() {
    impl_->vertices.clear();
}

int RotoMask::vertexCount() const {
    return static_cast<int>(impl_->vertices.size());
}

std::vector<RotoMask::VertexID> RotoMask::vertexIDs() const {
    NamedVector<VertexID> ids;
    for (const auto* pair : impl_->verticesInPathOrder()) {
        ids.push_back(pair->first);
    }
    return ids.toStdVector();
}

// ========================================
// 頂点位置・制御点
// ========================================

void RotoMask::setVertexPosition(VertexID id, const QPointF& position, double time) {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        it->second.position.setValue(position, time);
    }
}

QPointF RotoMask::vertexPosition(VertexID id, double time) const {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        return it->second.position.valueAt(time);
    }
    return QPointF();
}

void RotoMask::setInTangent(VertexID id, const QPointF& tangent, double time) {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        it->second.inTangent.setValue(tangent, time);
    }
}

QPointF RotoMask::inTangent(VertexID id, double time) const {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        return it->second.inTangent.valueAt(time);
    }
    return QPointF();
}

void RotoMask::setOutTangent(VertexID id, const QPointF& tangent, double time) {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        it->second.outTangent.setValue(tangent, time);
    }
}

QPointF RotoMask::outTangent(VertexID id, double time) const {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        return it->second.outTangent.valueAt(time);
    }
    return QPointF();
}

RotoVertex RotoMask::getVertex(VertexID id, double time) const {
    return RotoVertex(
        vertexPosition(id, time),
        inTangent(id, time),
        outTangent(id, time)
    );
}

std::vector<RotoVertex> RotoMask::sampleVertices(double time) const {
    NamedVector<RotoVertex> result{makeNamedVector<RotoVertex>(ContainerName{"RotoMaskSampleVertices"})};
    // パス順序でソート（ID採番順とは独立）
    const auto sorted = impl_->verticesInPathOrder();

    for (const auto* pair : sorted) {
        result.add(RotoVertex(
            pair->second.position.valueAt(time),
            pair->second.inTangent.valueAt(time),
            pair->second.outTangent.valueAt(time)
        ));
    }
    return result.toStdVector();
}

// ========================================
// パス属性
// ========================================

bool RotoMask::isClosed() const { return impl_->closed; }
void RotoMask::setClosed(bool closed) { impl_->closed = closed; }

QString RotoMask::name() const { return impl_->name; }
void RotoMask::setName(const QString& name) { impl_->name = name; }

// ========================================
// マスク属性
// ========================================

RotoMaskMode RotoMask::mode() const { return impl_->mode; }
void RotoMask::setMode(RotoMaskMode mode) { impl_->mode = mode; }

void RotoMask::setOpacity(float opacity, double time) {
    impl_->opacity.setValue(std::clamp(opacity, 0.0f, 1.0f), time);
}

float RotoMask::opacity(double time) const {
    return impl_->opacity.valueAt(time);
}

void RotoMask::setFeather(float feather, double time) {
    impl_->feather.setValue(std::max(0.0f, feather), time);
}

float RotoMask::feather(double time) const {
    return impl_->feather.valueAt(time);
}

void RotoMask::setExpansion(float expansion, double time) {
    impl_->expansion.setValue(expansion, time);
}

float RotoMask::expansion(double time) const {
    return impl_->expansion.valueAt(time);
}

bool RotoMask::isInverted() const { return impl_->inverted; }
void RotoMask::setInverted(bool inverted) { impl_->inverted = inverted; }

// ========================================
// アニメーション
// ========================================

bool RotoMask::isAnimated() const {
    if (impl_->opacity.isAnimated() || impl_->feather.isAnimated() || impl_->expansion.isAnimated()) {
        return true;
    }
    for (const auto& pair : impl_->vertices) {
        if (pair.second.position.isAnimated() ||
            pair.second.inTangent.isAnimated() ||
            pair.second.outTangent.isAnimated()) {
            return true;
        }
    }
    return false;
}

std::vector<double> RotoMask::keyframeTimes() const {
    std::set<double> times;
    
    // 全プロパティからキーフレーム時刻を収集
    for (const auto& t : impl_->opacity.keyframeTimes()) times.insert(t);
    for (const auto& t : impl_->feather.keyframeTimes()) times.insert(t);
    for (const auto& t : impl_->expansion.keyframeTimes()) times.insert(t);
    
    for (const auto& pair : impl_->vertices) {
        for (const auto& t : pair.second.position.keyframeTimes()) times.insert(t);
        for (const auto& t : pair.second.inTangent.keyframeTimes()) times.insert(t);
        for (const auto& t : pair.second.outTangent.keyframeTimes()) times.insert(t);
    }
    
    NamedVector<double> result;
    for (const auto time : times) {
        result.push_back(time);
    }
    return result.toStdVector();
}

double RotoMask::startTime() const {
    auto times = keyframeTimes();
    return times.empty() ? 0.0 : times.front();
}

double RotoMask::endTime() const {
    auto times = keyframeTimes();
    return times.empty() ? 0.0 : times.back();
}

void RotoMask::addKeyframe(double time) {
    // 現在の全プロパティ値をその時間にキーフレーム追加
    for (auto& pair : impl_->vertices) {
        pair.second.position.setValue(pair.second.position.valueAt(time), time);
        pair.second.inTangent.setValue(pair.second.inTangent.valueAt(time), time);
        pair.second.outTangent.setValue(pair.second.outTangent.valueAt(time), time);
    }
    impl_->opacity.setValue(impl_->opacity.valueAt(time), time);
    impl_->feather.setValue(impl_->feather.valueAt(time), time);
    impl_->expansion.setValue(impl_->expansion.valueAt(time), time);
}

void RotoMask::removeKeyframe(double time) {
    if (!std::isfinite(time)) return;
    for (auto& pair : impl_->vertices) {
        pair.second.position.removeKeyframe(time);
        pair.second.inTangent.removeKeyframe(time);
        pair.second.outTangent.removeKeyframe(time);
    }
    impl_->opacity.removeKeyframe(time);
    impl_->feather.removeKeyframe(time);
    impl_->expansion.removeKeyframe(time);
}

// ========================================
// 補間設定
// ========================================

void RotoMask::setPositionInterpolation(VertexID id, Interpolation interp) {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        it->second.interpolation = interp;
        it->second.position.setDefaultInterpolation(interp);
        it->second.inTangent.setDefaultInterpolation(interp);
        it->second.outTangent.setDefaultInterpolation(interp);
        for (const double time : it->second.position.keyframeTimes()) {
            it->second.position.setInterpolation(time, interp);
        }
        for (const double time : it->second.inTangent.keyframeTimes()) {
            it->second.inTangent.setInterpolation(time, interp);
        }
        for (const double time : it->second.outTangent.keyframeTimes()) {
            it->second.outTangent.setInterpolation(time, interp);
        }
    }
}

RotoMask::Interpolation RotoMask::positionInterpolation(VertexID id) const {
    auto it = impl_->vertices.find(id);
    if (it != impl_->vertices.end()) {
        return it->second.interpolation;
    }
    return Interpolation::Bezier;
}

// ========================================
// ラスタライズ
// ========================================

void RotoMask::rasterize(double time, int width, int height, float* outData) const {
    if (!outData || width <= 0 || height <= 0) return;
    const auto rowWidth = static_cast<std::size_t>(width);
    if (rowWidth > std::numeric_limits<std::size_t>::max() /
                       static_cast<std::size_t>(height)) return;
    const std::size_t pixelCount = rowWidth * static_cast<std::size_t>(height);
    // 初期化
    std::fill(outData, outData + pixelCount, 0.0f);
    
    auto verts = sampleVertices(time);
    if (verts.empty()) return;
    
    // ポリゴン生成
    auto poly = impl_->toPolygon(verts, 16);
    if (poly.empty()) return;
    
    // 簡易的なラスタライズ（スキャンライン）
    // 実際の実装ではOpenCVなどを使用
    Parallel::ForPixels(0, height, width, height, [&](int y) {
        const std::size_t rowStart = static_cast<std::size_t>(y) * rowWidth;
        for (int x = 0; x < width; ++x) {
            // ポイントインポリゴンテスト
            bool inside = false;
            int n = static_cast<int>(poly.size());
            for (int i = 0, j = n - 1; i < n; j = i++) {
                if (((poly[i].y() > y) != (poly[j].y() > y)) &&
                    (x < (poly[j].x() - poly[i].x()) * (y - poly[i].y()) / 
                          (poly[j].y() - poly[i].y()) + poly[i].x())) {
                    inside = !inside;
                }
            }
            outData[rowStart + static_cast<std::size_t>(x)] = inside ? 1.0f : 0.0f;
        }
    });
    
    // フェザー適用（分離ボックスぼかしで近似したガウシアン）
    float f = feather(time);
    if (f > 0.5f) {
        const int radius = std::clamp(static_cast<int>(std::ceil(f)), 1, 64);
        const int diameter = radius * 2 + 1;
        std::vector<float> horizontal(static_cast<size_t>(width) * height, 0.0f);
        Parallel::ForPixels(0, height, width, height, [&](int y) {
            const std::size_t rowStart = static_cast<std::size_t>(y) * rowWidth;
            for (int x = 0; x < width; ++x) {
                float sum = 0.0f;
                for (int dx = -radius; dx <= radius; ++dx) {
                    const auto sampleX = std::clamp<std::int64_t>(
                        static_cast<std::int64_t>(x) + dx, 0,
                        static_cast<std::int64_t>(width) - 1);
                    sum += outData[rowStart + static_cast<std::size_t>(sampleX)];
                }
                horizontal[rowStart + static_cast<std::size_t>(x)] =
                    sum / static_cast<float>(diameter);
            }
        });
        Parallel::ForPixels(0, height, width, height, [&](int y) {
            const std::size_t rowStart = static_cast<std::size_t>(y) * rowWidth;
            for (int x = 0; x < width; ++x) {
                float sum = 0.0f;
                for (int dy = -radius; dy <= radius; ++dy) {
                    const auto sampleY = std::clamp<std::int64_t>(
                        static_cast<std::int64_t>(y) + dy, 0,
                        static_cast<std::int64_t>(height) - 1);
                    const std::size_t sampleRow =
                        static_cast<std::size_t>(sampleY) * rowWidth;
                    sum += horizontal[sampleRow + static_cast<std::size_t>(x)];
                }
                outData[rowStart + static_cast<std::size_t>(x)] =
                    sum / static_cast<float>(diameter);
            }
        });
    }

    // 拡張/収縮
    float exp = expansion(time);
    if (std::abs(exp) > 0.5f) {
        const int radius = std::clamp(static_cast<int>(std::ceil(std::abs(exp))), 1, 64);
        const int diameter = radius * 2 + 1;
        std::vector<float> morphed(static_cast<size_t>(width) * height, 0.0f);
        const bool dilate = exp > 0.0f;
        Parallel::ForPixels(0, height, width, height, [&](int y) {
            const std::size_t rowStart = static_cast<std::size_t>(y) * rowWidth;
            for (int x = 0; x < width; ++x) {
                float value = dilate ? 0.0f : 1.0f;
                for (int dy = -radius; dy <= radius; ++dy) {
                    for (int dx = -radius; dx <= radius; ++dx) {
                        const auto sampleY = std::clamp<std::int64_t>(
                            static_cast<std::int64_t>(y) + dy, 0,
                            static_cast<std::int64_t>(height) - 1);
                        const auto sampleX = std::clamp<std::int64_t>(
                            static_cast<std::int64_t>(x) + dx, 0,
                            static_cast<std::int64_t>(width) - 1);
                        const std::size_t sampleRow =
                            static_cast<std::size_t>(sampleY) * rowWidth;
                        const float sample = outData[
                            sampleRow + static_cast<std::size_t>(sampleX)];
                        value = dilate ? std::max(value, sample) : std::min(value, sample);
                    }
                }
                morphed[rowStart + static_cast<std::size_t>(x)] = value;
            }
        });
        std::copy(morphed.begin(), morphed.end(), outData);
    }

    // 不透明度適用
    float op = opacity(time);
    if (op < 1.0f) {
        Parallel::ForPixels(0, height, width, height, [&](int y) {
            const std::size_t rowStart = static_cast<std::size_t>(y) * rowWidth;
            for (int x = 0; x < width; ++x) {
                outData[rowStart + static_cast<std::size_t>(x)] *= op;
            }
        });
    }
    
    // 反転
    if (impl_->inverted) {
        Parallel::ForPixels(0, height, width, height, [&](int y) {
            const std::size_t rowStart = static_cast<std::size_t>(y) * rowWidth;
            for (int x = 0; x < width; ++x) {
                const std::size_t pixel = rowStart + static_cast<std::size_t>(x);
                outData[pixel] = 1.0f - outData[pixel];
            }
        });
    }
}

QRectF RotoMask::boundingBox(double time) const {
    auto verts = sampleVertices(time);
    if (verts.empty()) return QRectF();

    // アンカーだけでなくベジェ外形（平坦化ポリゴン）から求める
    const auto poly = impl_->toPolygon(verts, 16);
    if (poly.empty()) return QRectF();

    qreal minX = std::numeric_limits<qreal>::max();
    qreal minY = std::numeric_limits<qreal>::max();
    qreal maxX = std::numeric_limits<qreal>::lowest();
    qreal maxY = std::numeric_limits<qreal>::lowest();
    bool hasFinitePoint = false;

    for (const auto& p : poly) {
        if (!std::isfinite(p.x()) || !std::isfinite(p.y())) {
            continue;
        }
        hasFinitePoint = true;
        minX = std::min(minX, p.x());
        minY = std::min(minY, p.y());
        maxX = std::max(maxX, p.x());
        maxY = std::max(maxY, p.y());
    }
    if (!hasFinitePoint) return QRectF();

    // ラスタライズで実際に影響する範囲（正の拡張とフェザー）まで広げる
    const double pad = std::max(0.0, static_cast<double>(expansion(time)))
        + std::max(0.0, static_cast<double>(feather(time)));
    return QRectF(minX, minY, maxX - minX, maxY - minY)
        .adjusted(-pad, -pad, pad, pad);
}

// ========================================
// ユーティリティ
// ========================================

RotoMask RotoMask::clone() const {
    return RotoMask(*this);
}

void RotoMask::copyKeyframesFrom(const RotoMask& other, double timeOffset) {
    if (!std::isfinite(timeOffset)) return;

    impl_->closed = other.impl_->closed;
    impl_->inverted = other.impl_->inverted;
    impl_->mode = other.impl_->mode;
    impl_->name = other.impl_->name;
    impl_->opacity.copyShiftedFrom(other.impl_->opacity, timeOffset);
    impl_->feather.copyShiftedFrom(other.impl_->feather, timeOffset);
    impl_->expansion.copyShiftedFrom(other.impl_->expansion, timeOffset);

    impl_->vertices.clear();
    impl_->nextVertexID = other.impl_->nextVertexID;
    impl_->nextOrderKey = other.impl_->nextOrderKey;
    for (const auto& [id, sourceVertex] : other.impl_->vertices) {
        VertexData vertex;
        vertex.id = id;
        vertex.orderKey = sourceVertex.orderKey;
        vertex.interpolation = sourceVertex.interpolation;
        vertex.position.copyShiftedFrom(sourceVertex.position, timeOffset);
        vertex.inTangent.copyShiftedFrom(sourceVertex.inTangent, timeOffset);
        vertex.outTangent.copyShiftedFrom(sourceVertex.outTangent, timeOffset);
        impl_->vertices.emplace(id, std::move(vertex));
    }
}

void RotoMask::reverse() {
    // パス順序を反転する。頂点IDは保持するため、アニメーショントラックは
    // 反転後も同じ頂点を指し続ける（旧実装のID再採番では参照が壊れた）。
    auto ordered = impl_->verticesInPathOrder();
    std::reverse(ordered.begin(), ordered.end());
    std::vector<std::pair<int, VertexData>> sorted;
    sorted.reserve(ordered.size());
    for (const auto* pair : ordered) {
        sorted.emplace_back(pair->first, pair->second);
    }

    // タンジェントも反転
    for (auto& pair : sorted) {
        auto inT = pair.second.inTangent;
        pair.second.inTangent = pair.second.outTangent;
        pair.second.outTangent = inT;
    }

    impl_->vertices.clear();
    for (auto& pair : sorted) {
        pair.second.orderKey = impl_->nextOrderKey++;
        impl_->vertices.emplace(pair.first, std::move(pair.second));
    }
}

} // namespace ArtifactCore
