module;

#include <QObject>
#include <QJsonObject>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPointF>
#include <clipper2/clipper.h>
#include <wobjectdefs.h>
#include <wobjectimpl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <memory>
#include <vector>

export module Shape.AeOperators;

import Shape.Operator;
import Container.NamedVector;
import Shape.Path;
import Shape.Types;

export namespace ArtifactCore {

namespace detail {

inline double length(const QPointF& v)
{
    return std::hypot(v.x(), v.y());
}

inline double distance(const QPointF& a, const QPointF& b)
{
    return length(b - a);
}

inline QPointF transformRadially(
    const QPointF& point,
    const QPointF& center,
    double maxRadius,
    double strength,
    double twistDegrees)
{
    QPointF delta = point - center;
    const double radius = length(delta);
    if (radius <= 1e-6 || maxRadius <= 1e-6) {
        return point;
    }

    const double normalized = std::clamp(radius / maxRadius, 0.0, 1.0);
    const double influence = 1.0 - normalized;

    double scale = 1.0 + strength * influence;
    if (scale < 0.0) {
        scale = 0.0;
    }

    QPointF warped = center + delta * scale;

    if (std::abs(twistDegrees) > 1e-6) {
        const double angle = twistDegrees * influence * (std::numbers::pi / 180.0);
        const double c = std::cos(angle);
        const double s = std::sin(angle);
        const QPointF fromCenter = warped - center;
        warped = QPointF(
            center.x() + fromCenter.x() * c - fromCenter.y() * s,
            center.y() + fromCenter.x() * s + fromCenter.y() * c);
    }

    return warped;
}

inline double maxRadiusFromCenter(const ShapePath& path, const QPointF& center)
{
    double maxRadius = 0.0;
    for (const auto& command : path.commands()) {
        switch (command.type) {
        case PathCommandType::MoveTo:
        case PathCommandType::LineTo:
            maxRadius = std::max(maxRadius, distance(command.points[0], center));
            break;
        case PathCommandType::QuadTo:
            maxRadius = std::max(maxRadius, distance(command.points[0], center));
            maxRadius = std::max(maxRadius, distance(command.points[1], center));
            break;
        case PathCommandType::CubicTo:
            maxRadius = std::max(maxRadius, distance(command.points[0], center));
            maxRadius = std::max(maxRadius, distance(command.points[1], center));
            maxRadius = std::max(maxRadius, distance(command.points[2], center));
            break;
        case PathCommandType::Close:
            break;
        }
    }
    return maxRadius;
}

inline ShapePath warpPath(
    const ShapePath& path,
    const QPointF& center,
    double maxRadius,
    double strength,
    double twistDegrees)
{
    ShapePath result;
    for (const auto& command : path.commands()) {
        switch (command.type) {
        case PathCommandType::MoveTo:
            result.moveTo(transformRadially(command.points[0], center, maxRadius, strength, twistDegrees));
            break;
        case PathCommandType::LineTo:
            result.lineTo(transformRadially(command.points[0], center, maxRadius, strength, twistDegrees));
            break;
        case PathCommandType::QuadTo:
            result.quadTo(
                transformRadially(command.points[0], center, maxRadius, strength, twistDegrees),
                transformRadially(command.points[1], center, maxRadius, strength, twistDegrees));
            break;
        case PathCommandType::CubicTo:
            result.cubicTo(
                transformRadially(command.points[0], center, maxRadius, strength, twistDegrees),
                transformRadially(command.points[1], center, maxRadius, strength, twistDegrees),
                transformRadially(command.points[2], center, maxRadius, strength, twistDegrees));
            break;
        case PathCommandType::Close:
            result.close();
            break;
        }
    }
    return result;
}

inline Qt::PenJoinStyle toJoinStyle(LineJoin join)
{
    switch (join) {
    case LineJoin::Round: return Qt::RoundJoin;
    case LineJoin::Bevel: return Qt::BevelJoin;
    case LineJoin::Miter:
    default:
        return Qt::MiterJoin;
    }
}

// --- Clipper2 boolean operations -------------------------------------------
// MergePaths and (via the stroker outline) OffsetPaths used to delegate set
// operations to QPainterPath::united/subtracted/intersected, which is an
// opaque approximation that silently breaks on self-intersecting contours.
// The replacements below flatten each ShapePath to fill contours, normalize
// ring orientation by containment depth (outer rings positive signed area,
// holes negative) so NonZero fill is well defined in Qt's y-down space, run
// the exact integer Clipper2 engine at an adaptive scale, and stitch the
// result back into a single multi-contour ShapePath.

inline double signedContourArea(const std::vector<QPointF>& points)
{
    double area = 0.0;
    const size_t count = points.size();
    for (size_t i = 0; i < count; ++i) {
        const QPointF& a = points[i];
        const QPointF& b = points[(i + 1) % count];
        area += a.x() * b.y() - b.x() * a.y();
    }
    return area * 0.5;
}

inline bool contourContainsPoint(const QPointF& point,
                                 const std::vector<QPointF>& ring)
{
    bool inside = false;
    const size_t count = ring.size();
    for (size_t i = 0, j = count - 1; i < count; j = i++) {
        const QPointF& pi = ring[i];
        const QPointF& pj = ring[j];
        if ((pi.y() > point.y()) != (pj.y() > point.y()) &&
            point.x() < (pj.x() - pi.x()) * (point.y() - pi.y()) /
                            (pj.y() - pi.y()) + pi.x()) {
            inside = !inside;
        }
    }
    return inside;
}

inline std::vector<std::vector<QPointF>> shapePathFillContours(
    const ShapePath& path)
{
    std::vector<std::vector<QPointF>> contours;
    for (const auto& subpath : path.flattenSubpaths(0.1)) {
        std::vector<QPointF> points;
        points.reserve(subpath.size() + 1);
        for (const auto& segment : subpath) {
            if (!points.empty() && points.back() == segment.p0) {
                continue;
            }
            points.push_back(segment.p0);
        }
        if (!subpath.empty() &&
            (points.empty() || points.back() != subpath.back().p1)) {
            points.push_back(subpath.back().p1);
        }
        if (points.size() >= 2 && points.front() == points.back()) {
            points.pop_back();
        }
        bool finite = points.size() >= 3;
        for (const QPointF& point : points) {
            finite = finite && std::isfinite(point.x()) &&
                     std::isfinite(point.y());
        }
        if (finite) {
            contours.push_back(std::move(points));
        }
    }
    return contours;
}

inline void normalizeContourOrientations(
    std::vector<std::vector<QPointF>>& contours)
{
    for (size_t i = 0; i < contours.size(); ++i) {
        int depth = 0;
        for (size_t j = 0; j < contours.size(); ++j) {
            if (j != i &&
                contourContainsPoint(contours[i].front(), contours[j])) {
                ++depth;
            }
        }
        const bool wantPositive = (depth % 2) == 0;
        if ((signedContourArea(contours[i]) > 0.0) != wantPositive) {
            std::reverse(contours[i].begin(), contours[i].end());
        }
    }
}

inline double booleanCoordinateScale(
    const std::vector<std::vector<QPointF>>& first,
    const std::vector<std::vector<QPointF>>& second)
{
    double minX = 0.0, minY = 0.0, maxX = 0.0, maxY = 0.0;
    bool havePoint = false;
    const auto visit = [&](const std::vector<std::vector<QPointF>>& set) {
        for (const auto& contour : set) {
            for (const QPointF& point : contour) {
                if (!havePoint) {
                    minX = maxX = point.x();
                    minY = maxY = point.y();
                    havePoint = true;
                } else {
                    minX = std::min(minX, point.x());
                    maxX = std::max(maxX, point.x());
                    minY = std::min(minY, point.y());
                    maxY = std::max(maxY, point.y());
                }
            }
        }
    };
    visit(first);
    visit(second);
    const double extent = havePoint ? std::max(maxX - minX, maxY - minY) : 0.0;
    if (!(extent > 1e-9)) {
        return 1000.0;
    }
    return std::clamp(1e9 / extent, 1.0, 1e7);
}

inline Clipper2Lib::Paths64 contoursToClipperPaths(
    const std::vector<std::vector<QPointF>>& contours, double scale)
{
    Clipper2Lib::Paths64 out;
    for (const auto& contour : contours) {
        Clipper2Lib::Path64 path;
        path.reserve(contour.size());
        for (const QPointF& point : contour) {
            const Clipper2Lib::Point64 scaled(
                static_cast<int64_t>(std::llround(point.x() * scale)),
                static_cast<int64_t>(std::llround(point.y() * scale)));
            if (!path.empty() && path.back() == scaled) {
                continue;
            }
            path.push_back(scaled);
        }
        if (path.size() >= 2 && path.front() == path.back()) {
            path.pop_back();
        }
        if (path.size() >= 3) {
            out.push_back(std::move(path));
        }
    }
    return out;
}

inline std::vector<ShapePath> booleanCombinePaths(
    const std::vector<ShapePath>& subject,
    const std::vector<ShapePath>& clip,
    Clipper2Lib::ClipType clipType)
{
    std::vector<std::vector<QPointF>> subjectContours;
    for (const ShapePath& path : subject) {
        for (auto& contour : shapePathFillContours(path)) {
            subjectContours.push_back(std::move(contour));
        }
    }
    std::vector<std::vector<QPointF>> clipContours;
    for (const ShapePath& path : clip) {
        for (auto& contour : shapePathFillContours(path)) {
            clipContours.push_back(std::move(contour));
        }
    }
    if (subjectContours.empty() && clipContours.empty()) {
        return {};
    }
    PathFillRule fillRule = PathFillRule::Winding;
    for (const ShapePath& path : subject) {
        fillRule = path.fillRule();
        break;
    }
    if (subject.empty()) {
        for (const ShapePath& path : clip) {
            fillRule = path.fillRule();
            break;
        }
    }
    normalizeContourOrientations(subjectContours);
    normalizeContourOrientations(clipContours);
    const double scale = booleanCoordinateScale(subjectContours, clipContours);
    const Clipper2Lib::Paths64 subjects =
        contoursToClipperPaths(subjectContours, scale);
    const Clipper2Lib::Paths64 clips =
        contoursToClipperPaths(clipContours, scale);
    const Clipper2Lib::FillRule clipperFillRule =
        fillRule == PathFillRule::EvenOdd ? Clipper2Lib::FillRule::EvenOdd
                                           : Clipper2Lib::FillRule::NonZero;
    const Clipper2Lib::Paths64 solution = Clipper2Lib::BooleanOp(
        clipType, clipperFillRule, subjects, clips);

    ShapePath combined;
    combined.setFillRule(fillRule);
    for (const Clipper2Lib::Path64& contour : solution) {
        std::vector<QPointF> points;
        points.reserve(contour.size());
        for (const Clipper2Lib::Point64& point : contour) {
            const QPointF scaled(
                static_cast<double>(point.x) / scale,
                static_cast<double>(point.y) / scale);
            if (!points.empty() && points.back() == scaled) {
                continue;
            }
            points.push_back(scaled);
        }
        if (points.size() >= 2 && points.front() == points.back()) {
            points.pop_back();
        }
        if (points.size() < 3 ||
            std::abs(signedContourArea(points)) <= 1e-12) {
            continue;
        }
        combined.moveTo(points.front());
        for (size_t i = 1; i < points.size(); ++i) {
            combined.lineTo(points[i]);
        }
        combined.close();
    }
    if (combined.isEmpty()) {
        return {};
    }
    return {std::move(combined)};
}

} // namespace detail

class MergePaths : public ShapeOperator {
    W_OBJECT(MergePaths)
public:
    enum Mode {
        Add = 0,
        Subtract = 1,
        Intersect = 2,
        Difference = 3,
        Merge = 4
    };

    explicit MergePaths(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::MergePaths, parent) {}

    int mode() const { return static_cast<int>(mode_); }
    void setMode(int mode)
    {
        const Mode next = static_cast<Mode>(std::clamp(mode, 0, 4));
        if (mode_ != next) {
            mode_ = next;
            emit modeChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<MergePaths>();
        copy->setMode(mode());
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["mode"] = static_cast<int>(mode_);
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("mode")) setMode(obj["mode"].toInt());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        if (inputPaths.empty()) {
            return {};
        }
        if (mode_ == Merge) {
            // 単純結合: 複数パスをそのまま結合し、fill rule が輪郭を解釈する。
            ShapePath combined = inputPaths.front();
            for (size_t i = 1; i < inputPaths.size(); ++i) {
                combined.addPath(inputPaths[i]);
            }
            return {std::move(combined)};
        }

        Clipper2Lib::ClipType clipType = Clipper2Lib::ClipType::Union;
        switch (mode_) {
        case Add: clipType = Clipper2Lib::ClipType::Union; break;
        case Subtract: clipType = Clipper2Lib::ClipType::Difference; break;
        case Intersect: clipType = Clipper2Lib::ClipType::Intersection; break;
        case Difference: clipType = Clipper2Lib::ClipType::Xor; break;
        case Merge: break;
        }
        // Left fold of pairwise boolean operations, matching the previous
        // sequential QPainterPath evaluation order.
        std::vector<ShapePath> result{inputPaths.front()};
        for (size_t i = 1; i < inputPaths.size(); ++i) {
            result = detail::booleanCombinePaths(
                result, {inputPaths[i]}, clipType);
        }
        return result;
    }

    void modeChanged() W_SIGNAL(modeChanged);

private:
    Mode mode_ = Add;
};

class OffsetPaths : public ShapeOperator {
    W_OBJECT(OffsetPaths)
    Q_PROPERTY(float offset READ offset WRITE setOffset NOTIFY offsetChanged)
    Q_PROPERTY(int join READ joinValue WRITE setJoinValue NOTIFY joinChanged)
    Q_PROPERTY(float miterLimit READ miterLimit WRITE setMiterLimit NOTIFY miterLimitChanged)

public:
    explicit OffsetPaths(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::OffsetPaths, parent) {}

    float offset() const { return offset_; }
    void setOffset(float offset)
    {
        if (offset_ != offset) {
            offset_ = offset;
            emit offsetChanged();
        }
    }

    LineJoin join() const { return join_; }
    int joinValue() const { return static_cast<int>(join_); }
    void setJoin(LineJoin join)
    {
        if (join_ != join) {
            join_ = join;
            emit joinChanged();
        }
    }

    void setJoinValue(int join)
    {
        setJoin(static_cast<LineJoin>(std::clamp(join, 0, 2)));
    }

    float miterLimit() const { return miterLimit_; }
    void setMiterLimit(float miterLimit)
    {
        if (miterLimit_ != miterLimit) {
            miterLimit_ = miterLimit;
            emit miterLimitChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<OffsetPaths>();
        copy->setOffset(offset_);
        copy->setJoin(join_);
        copy->setMiterLimit(miterLimit_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["offset"] = (double)offset_;
        obj["join"] = static_cast<int>(join_);
        obj["miterLimit"] = (double)miterLimit_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("offset")) setOffset(obj["offset"].toDouble());
        if (obj.contains("join")) setJoin(static_cast<LineJoin>(obj["join"].toInt()));
        if (obj.contains("miterLimit")) setMiterLimit(obj["miterLimit"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        if (inputPaths.empty() || std::abs(offset_) <= 1e-6f) {
            return inputPaths;
        }

        for (const auto& path : inputPaths) {
            const QPainterPath source = path.toPainterPath();
            if (source.isEmpty()) {
                continue;
            }

            QPainterPathStroker stroker;
            stroker.setWidth(std::abs(offset_) * 2.0);
            stroker.setJoinStyle(detail::toJoinStyle(join_));
            stroker.setMiterLimit(miterLimit_);

            const QPainterPath stroke = stroker.createStroke(source);
            // The stroker only builds the outline; the set operation itself
            // runs on the exact Clipper2 engine (see booleanCombinePaths).
            const ShapePath strokeShape = ShapePath::fromPainterPath(stroke);
            auto offsetPaths = detail::booleanCombinePaths(
                {path}, {strokeShape},
                offset_ > 0.0f ? Clipper2Lib::ClipType::Union
                               : Clipper2Lib::ClipType::Difference);
            for (auto& offsetPath : offsetPaths) {
                result.push_back(std::move(offsetPath));
            }
        }

        return result.toStdVector();
    }

signals:
    void offsetChanged() W_SIGNAL(offsetChanged);
    void joinChanged() W_SIGNAL(joinChanged);
    void miterLimitChanged() W_SIGNAL(miterLimitChanged);

private:
    float offset_ = 10.0f;
    LineJoin join_ = LineJoin::Miter;
    float miterLimit_ = 4.0f;
};

class PuckerBloat : public ShapeOperator {
    W_OBJECT(PuckerBloat)
    Q_PROPERTY(float amount READ amount WRITE setAmount NOTIFY amountChanged)

public:
    explicit PuckerBloat(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::PuckerBloat, parent) {}

    float amount() const { return amount_; }
    void setAmount(float amount)
    {
        if (amount_ != amount) {
            amount_ = amount;
            emit amountChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<PuckerBloat>();
        copy->setAmount(amount_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["amount"] = (double)amount_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("amount")) setAmount(obj["amount"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        for (const auto& path : inputPaths) {
            const QPointF center = path.boundingRect().center();
            const double maxRadius = detail::maxRadiusFromCenter(path, center);
            const double strength = std::clamp(static_cast<double>(amount_) / 100.0, -1.0, 1.0);
            result.push_back(detail::warpPath(path, center, maxRadius, strength, 0.0));
        }

        return result.toStdVector();
    }

signals:
    void amountChanged() W_SIGNAL(amountChanged);

private:
    float amount_ = 0.0f;
};

class Twist : public ShapeOperator {
    W_OBJECT(Twist)
    Q_PROPERTY(float angle READ angle WRITE setAngle NOTIFY angleChanged)

public:
    explicit Twist(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::Twist, parent) {}

    float angle() const { return angle_; }
    void setAngle(float angle)
    {
        if (angle_ != angle) {
            angle_ = angle;
            emit angleChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<Twist>();
        copy->setAngle(angle_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["angle"] = (double)angle_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("angle")) setAngle(obj["angle"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        for (const auto& path : inputPaths) {
            const QPointF center = path.boundingRect().center();
            const double maxRadius = detail::maxRadiusFromCenter(path, center);
            result.push_back(detail::warpPath(path, center, maxRadius, 0.0, static_cast<double>(angle_)));
        }

        return result.toStdVector();
    }

signals:
    void angleChanged() W_SIGNAL(angleChanged);

private:
    float angle_ = 0.0f;
};

class RoundedCorners : public ShapeOperator {
    W_OBJECT(RoundedCorners)
    Q_PROPERTY(float radius READ radius WRITE setRadius NOTIFY radiusChanged)

public:
    explicit RoundedCorners(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::RoundedCorners, parent) {}

    float radius() const { return radius_; }
    void setRadius(float radius)
    {
        if (radius_ != radius) {
            radius_ = radius;
            emit radiusChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<RoundedCorners>();
        copy->setRadius(radius_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["radius"] = (double)radius_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("radius")) setRadius(obj["radius"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        for (const auto& path : inputPaths) {
            QPainterPath rounded;
            const auto segments = path.toSegments();
            if (segments.empty()) {
                result.push_back(path);
                continue;
            }

            const double r = std::max(0.0f, radius_);
            const double clampRadius = std::min(r, 100000.0);

            rounded.moveTo(segments.front().p0);
            for (const auto& segment : segments) {
                const QPointF start = segment.p0;
                const QPointF end = segment.p1;
                const QPointF inVec = segment.cp1 - start;
                const QPointF outVec = segment.cp2 - end;

                const double inLen = detail::length(inVec);
                const double outLen = detail::length(outVec);
                const double localRadius = std::min({clampRadius, inLen / 2.0, outLen / 2.0});

                if (localRadius <= 1e-6) {
                    rounded.lineTo(end);
                    continue;
                }

                const QPointF inDir = inLen > 1e-6 ? inVec / inLen : QPointF();
                const QPointF outDir = outLen > 1e-6 ? outVec / outLen : QPointF();
                const QPointF p0 = start + inDir * localRadius;
                const QPointF p3 = end - outDir * localRadius;

                if (segment.p0 == segment.cp1 && segment.cp2 == segment.p1) {
                    rounded.lineTo(p0);
                    rounded.cubicTo(p0, p3, p3);
                } else {
                    rounded.lineTo(p0);
                    const QPointF c1 = p0 + inDir * (localRadius * 0.5522847498);
                    const QPointF c2 = p3 - outDir * (localRadius * 0.5522847498);
                    rounded.cubicTo(c1, c2, p3);
                }
            }

            if (path.isClosed()) {
                rounded.closeSubpath();
            }
            result.push_back(ShapePath::fromPainterPath(rounded.simplified()));
        }

        return result.toStdVector();
    }

signals:
    void radiusChanged() W_SIGNAL(radiusChanged);

private:
    float radius_ = 8.0f;
};

class WigglePaths : public ShapeOperator {
    W_OBJECT(WigglePaths)
    Q_PROPERTY(float amount READ amount WRITE setAmount NOTIFY amountChanged)
    Q_PROPERTY(float frequency READ frequency WRITE setFrequency NOTIFY frequencyChanged)

public:
    explicit WigglePaths(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::WigglePaths, parent) {}

    float amount() const { return amount_; }
    void setAmount(float amount)
    {
        if (amount_ != amount) {
            amount_ = amount;
            emit amountChanged();
        }
    }

    float frequency() const { return frequency_; }
    void setFrequency(float frequency)
    {
        if (frequency_ != frequency) {
            frequency_ = frequency;
            emit frequencyChanged();
        }
    }

    float temporalPhase() const { return temporalPhase_; }
    void setTemporalPhase(float phase) { temporalPhase_ = phase; }

    int detail() const { return detail_; }
    void setDetail(int detail) { detail_ = std::clamp(detail, 1, 64); }

    float correlation() const { return correlation_; }
    void setCorrelation(float correlation) {
        correlation_ = std::clamp(correlation, 0.0f, 1.0f);
    }

    bool smooth() const { return smooth_; }
    void setSmooth(bool smooth) { smooth_ = smooth; }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<WigglePaths>();
        copy->setAmount(amount_);
        copy->setFrequency(frequency_);
        copy->setTemporalPhase(temporalPhase_);
        copy->setDetail(detail_);
        copy->setCorrelation(correlation_);
        copy->setSmooth(smooth_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["amount"] = (double)amount_;
        obj["frequency"] = (double)frequency_;
        obj["temporalPhase"] = (double)temporalPhase_;
        obj["detail"] = detail_;
        obj["correlation"] = (double)correlation_;
        obj["smooth"] = smooth_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("amount")) setAmount(obj["amount"].toDouble());
        if (obj.contains("frequency")) setFrequency(obj["frequency"].toDouble());
        if (obj.contains("temporalPhase")) setTemporalPhase(obj["temporalPhase"].toDouble());
        if (obj.contains("detail")) setDetail(obj["detail"].toInt());
        if (obj.contains("correlation")) setCorrelation(obj["correlation"].toDouble());
        if (obj.contains("smooth")) setSmooth(obj["smooth"].toBool());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        for (const auto& path : inputPaths) {
            const QPointF center = path.boundingRect().center();
            const double maxRadius = detail::maxRadiusFromCenter(path, center);
            const double amplitude = std::max(0.0f, amount_);
            const double freq = std::max(0.0f, frequency_);
            ShapePath warped;
            const auto segments = path.toSegments();
            if (segments.empty()) {
                result.push_back(path);
                continue;
            }

            warped.moveTo(segments.front().p0);
            for (const auto& segment : segments) {
                auto wigglePoint = [&](const QPointF& p, double phase) {
                    QPointF radial = p - center;
                    QPointF tangent(-radial.y(), radial.x());
                    const double len = detail::length(tangent);
                    if (len <= 1e-6) {
                        return p;
                    }
                    tangent = tangent / len;
                    const double influence = maxRadius > 1e-6 ? std::clamp(detail::distance(p, center) / maxRadius, 0.0, 1.0) : 1.0;
                    const double offset = std::sin(phase + temporalPhase_ + p.x() * 0.013 + p.y() * 0.017) * amplitude * influence;
                    return p + tangent * offset;
                };

                warped.lineTo(wigglePoint(segment.p1, freq));
            }
            if (path.isClosed()) {
                warped.close();
            }
            result.push_back(warped);
        }

        return result.toStdVector();
    }

signals:
    void amountChanged() W_SIGNAL(amountChanged);
    void frequencyChanged() W_SIGNAL(frequencyChanged);

private:
    float amount_ = 8.0f;
    float frequency_ = 1.0f;
    float temporalPhase_ = 0.0f;
    int detail_ = 8;
    float correlation_ = 0.0f;
    bool smooth_ = true;
};

class ZigZag : public ShapeOperator {
    W_OBJECT(ZigZag)
    Q_PROPERTY(float amount READ amount WRITE setAmount NOTIFY amountChanged)
    Q_PROPERTY(float frequency READ frequency WRITE setFrequency NOTIFY frequencyChanged)

public:
    explicit ZigZag(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::ZigZag, parent) {}

    float amount() const { return amount_; }
    void setAmount(float amount)
    {
        if (amount_ != amount) {
            amount_ = amount;
            emit amountChanged();
        }
    }

    float frequency() const { return frequency_; }
    void setFrequency(float frequency)
    {
        if (frequency_ != frequency) {
            frequency_ = frequency;
            emit frequencyChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<ZigZag>();
        copy->setAmount(amount_);
        copy->setFrequency(frequency_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["amount"] = (double)amount_;
        obj["frequency"] = (double)frequency_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("amount")) setAmount(obj["amount"].toDouble());
        if (obj.contains("frequency")) setFrequency(obj["frequency"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        for (const auto& path : inputPaths) {
            const auto segments = path.toSegments();
            if (segments.empty()) {
                result.push_back(path);
                continue;
            }

            ShapePath warped;
            warped.moveTo(segments.front().p0);
            const double freq = std::max(0.0f, frequency_);
            const double amplitude = std::max(0.0f, amount_);
            for (size_t i = 0; i < segments.size(); ++i) {
                const auto& segment = segments[i];
                const QPointF dir = segment.p1 - segment.p0;
                const double len = detail::length(dir);
                if (len <= 1e-6) {
                    warped.lineTo(segment.p1);
                    continue;
                }
                const QPointF normal(-dir.y() / len, dir.x() / len);
                const double phase = static_cast<double>(i) * freq;
                const QPointF mid = segment.p0 + dir * 0.5;
                const QPointF peak = mid + normal * std::sin(phase) * amplitude;
                warped.lineTo(peak);
                warped.lineTo(segment.p1);
            }
            if (path.isClosed()) {
                warped.close();
            }
            result.push_back(warped);
        }

        return result.toStdVector();
    }

signals:
    void amountChanged() W_SIGNAL(amountChanged);
    void frequencyChanged() W_SIGNAL(frequencyChanged);

private:
    float amount_ = 8.0f;
    float frequency_ = 1.0f;
};

class HandDrawnWobble : public ShapeOperator {
    W_OBJECT(HandDrawnWobble)
    Q_PROPERTY(float wobbleAmount READ wobbleAmount WRITE setWobbleAmount NOTIFY wobbleAmountChanged)
    Q_PROPERTY(float wobbleFrequency READ wobbleFrequency WRITE setWobbleFrequency NOTIFY wobbleFrequencyChanged)
    Q_PROPERTY(float pressureJitter READ pressureJitter WRITE setPressureJitter NOTIFY pressureJitterChanged)
    Q_PROPERTY(float gapProbability READ gapProbability WRITE setGapProbability NOTIFY gapProbabilityChanged)

public:
    explicit HandDrawnWobble(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::HandDrawnWobble, parent) {}

    float wobbleAmount() const { return wobbleAmount_; }
    void setWobbleAmount(float v)
    {
        if (wobbleAmount_ != v) { wobbleAmount_ = v; emit wobbleAmountChanged(); }
    }

    float wobbleFrequency() const { return wobbleFrequency_; }
    void setWobbleFrequency(float v)
    {
        if (wobbleFrequency_ != v) { wobbleFrequency_ = v; emit wobbleFrequencyChanged(); }
    }

    float pressureJitter() const { return pressureJitter_; }
    void setPressureJitter(float v)
    {
        if (pressureJitter_ != v) { pressureJitter_ = v; emit pressureJitterChanged(); }
    }

    float gapProbability() const { return gapProbability_; }
    void setGapProbability(float v)
    {
        if (gapProbability_ != v) { gapProbability_ = v; emit gapProbabilityChanged(); }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<HandDrawnWobble>();
        copy->setWobbleAmount(wobbleAmount_);
        copy->setWobbleFrequency(wobbleFrequency_);
        copy->setPressureJitter(pressureJitter_);
        copy->setGapProbability(gapProbability_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["wobbleAmount"] = (double)wobbleAmount_;
        obj["wobbleFrequency"] = (double)wobbleFrequency_;
        obj["pressureJitter"] = (double)pressureJitter_;
        obj["gapProbability"] = (double)gapProbability_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("wobbleAmount")) setWobbleAmount(obj["wobbleAmount"].toDouble());
        if (obj.contains("wobbleFrequency")) setWobbleFrequency(obj["wobbleFrequency"].toDouble());
        if (obj.contains("pressureJitter")) setPressureJitter(obj["pressureJitter"].toDouble());
        if (obj.contains("gapProbability")) setGapProbability(obj["gapProbability"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        // 簡易ハッシュベースの疑似乱数（シード固定で再現性確保）
        auto hashNoise = [](double x, double y, double seed) -> double {
            uint64_t h = std::bit_cast<uint64_t>(x) * 374761393ULL +
                         std::bit_cast<uint64_t>(y) * 668265263ULL +
                         std::bit_cast<uint64_t>(seed) * 1274126177ULL;
            h = (h ^ (h >> 27)) * 0x3C79AC492BA7B653ULL;
            h = (h ^ (h >> 31));
            return static_cast<double>(h & 0x7FFFFFFF) / 2147483648.0;
        };

        // Perlin-like スムーズノイズ（xxHash ベース、方向偏り軽減）
        auto smoothNoise = [&](double x, double y, double seed) -> double {
            const double fx = std::floor(x);
            const double fy = std::floor(y);
            const double fracX = x - fx;
            const double fracY = y - fy;
            const double sx = fracX * fracX * (3.0 - 2.0 * fracX);
            const double sy = fracY * fracY * (3.0 - 2.0 * fracY);

            const double n00 = hashNoise(fx + 0.0, fy + 0.0, seed);
            const double n10 = hashNoise(fx + 1.0, fy + 0.0, seed);
            const double n01 = hashNoise(fx + 0.0, fy + 1.0, seed);
            const double n11 = hashNoise(fx + 1.0, fy + 1.0, seed);

            const double nx0 = n00 + (n10 - n00) * sx;
            const double nx1 = n01 + (n11 - n01) * sx;
            return nx0 + (nx1 - nx0) * sy;
        };

        for (const auto& path : inputPaths) {
            const auto segments = path.toSegments();
            if (segments.empty()) {
                result.push_back(path);
                continue;
            }

            const double amp = std::max(0.0f, wobbleAmount_);
            const double freq = std::max(0.1f, wobbleFrequency_);
            const double jit = std::clamp(0.0, static_cast<double>(pressureJitter_), 1.0);
            const double gapProb = std::clamp(0.0, static_cast<double>(gapProbability_), 0.95);

            ShapePath warped;
            bool gapActive = false;

            for (size_t i = 0; i < segments.size(); ++i) {
                const auto& seg = segments[i];

                // gapProbability に基づいてセグメントを間引く（かすれ表現）
                if (gapProb > 0.0 && i > 0) {
                    const double gapRoll = hashNoise(seg.p1.x(), seg.p1.y(), 999.0 + static_cast<double>(i));
                    gapActive = gapRoll < gapProb;
                }

                if (gapActive) {
                    // かすれ区間：スキップ（MoveTo は維持）
                    warped.lineTo(seg.p1);
                    continue;
                }

                // 筆圧風ジッター：振幅にランダム変調を掛ける
                const double pressureMod = 1.0 - jit * smoothNoise(seg.p1.x() * 0.1, seg.p1.y() * 0.1, 42.0);
                const double effectiveAmp = amp * (0.3 + 0.7 * pressureMod);

                auto wobblePoint = [&](const QPointF& p, double phase) -> QPointF {
                    const double noiseX = smoothNoise(p.x() * freq * 0.01, p.y() * freq * 0.01, phase);
                    const double noiseY = smoothNoise(p.x() * freq * 0.01 + 1000.0, p.y() * freq * 0.01 + 1000.0, phase + 500.0);
                    const double angle = noiseY * 2.0 * std::numbers::pi;
                    const double offset = (noiseX - 0.5) * 2.0 * effectiveAmp;
                    return QPointF(p.x() + std::cos(angle) * offset, p.y() + std::sin(angle) * offset);
                };

                // 制御点も揺らす
                if (seg.p0 == seg.cp1 && seg.cp2 == seg.p1) {
                    // 直線セグメント
                    if (i == 0) warped.moveTo(wobblePoint(seg.p0, 0.0));
                    warped.lineTo(wobblePoint(seg.p1, static_cast<double>(i)));
                } else {
                    // 曲線セグメント
                    if (i == 0) warped.moveTo(wobblePoint(seg.p0, 0.0));
                    const double phase = static_cast<double>(i);
                    warped.cubicTo(
                        wobblePoint(seg.cp1, phase + 0.1),
                        wobblePoint(seg.cp2, phase + 0.2),
                        wobblePoint(seg.p1, phase + 0.3));
                }
            }

            if (path.isClosed()) {
                warped.close();
            }
            result.push_back(warped);
        }

        return result.toStdVector();
    }

signals:
    void wobbleAmountChanged() W_SIGNAL(wobbleAmountChanged);
    void wobbleFrequencyChanged() W_SIGNAL(wobbleFrequencyChanged);
    void pressureJitterChanged() W_SIGNAL(pressureJitterChanged);
    void gapProbabilityChanged() W_SIGNAL(gapProbabilityChanged);

private:
    float wobbleAmount_ = 4.0f;
    float wobbleFrequency_ = 2.0f;
    float pressureJitter_ = 0.4f;
    float gapProbability_ = 0.0f;
};

class WavePaths : public ShapeOperator {
    W_OBJECT(WavePaths)
    Q_PROPERTY(float amount READ amount WRITE setAmount NOTIFY amountChanged)
    Q_PROPERTY(float frequency READ frequency WRITE setFrequency NOTIFY frequencyChanged)
    Q_PROPERTY(float phase READ phase WRITE setPhase NOTIFY phaseChanged)

public:
    explicit WavePaths(QObject* parent = nullptr)
        : ShapeOperator(ShapeOperatorType::WavePaths, parent) {}

    float amount() const { return amount_; }
    void setAmount(float amount)
    {
        if (amount_ != amount) {
            amount_ = amount;
            emit amountChanged();
        }
    }

    float frequency() const { return frequency_; }
    void setFrequency(float frequency)
    {
        if (frequency_ != frequency) {
            frequency_ = frequency;
            emit frequencyChanged();
        }
    }

    float phase() const { return phase_; }
    void setPhase(float phase)
    {
        if (phase_ != phase) {
            phase_ = phase;
            emit phaseChanged();
        }
    }

    std::unique_ptr<ShapeOperator> clone() const override
    {
        auto copy = std::make_unique<WavePaths>();
        copy->setAmount(amount_);
        copy->setFrequency(frequency_);
        copy->setPhase(phase_);
        return copy;
    }

    QJsonObject toJson() const override {
        QJsonObject obj;
        obj["amount"] = (double)amount_;
        obj["frequency"] = (double)frequency_;
        obj["phase"] = (double)phase_;
        return obj;
    }

    void fromJson(const QJsonObject& obj) override {
        if (obj.contains("amount")) setAmount(obj["amount"].toDouble());
        if (obj.contains("frequency")) setFrequency(obj["frequency"].toDouble());
        if (obj.contains("phase")) setPhase(obj["phase"].toDouble());
    }

    std::vector<ShapePath> process(const std::vector<ShapePath>& inputPaths) const override
    {
        NamedVector<ShapePath> result;
        result.reserve(inputPaths.size());

        const double amplitude = std::max(0.0, static_cast<double>(amount_));
        const double frequency = std::max(0.0, static_cast<double>(frequency_));
        const double phase = static_cast<double>(phase_);
        if (!(amplitude > 0.0) || !(frequency > 0.0)) {
            return inputPaths;
        }

        for (const auto& path : inputPaths) {
            const auto segments = path.toSegments();
            if (segments.empty()) {
                result.push_back(path);
                continue;
            }
            // Arclength table so the sine phase is uniform along the path.
            std::vector<double> lengths;
            lengths.reserve(segments.size());
            double total = 0.0;
            for (const auto& seg : segments) {
                double segLen = 0.0;
                if (seg.cp1 == seg.p0 && seg.cp2 == seg.p1) {
                    segLen = detail::distance(seg.p0, seg.p1);
                } else {
                    QPointF prev = seg.p0;
                    for (int i = 1; i <= 10; ++i) {
                        const QPointF curr = seg.pointAt(static_cast<double>(i) / 10.0);
                        segLen += detail::distance(prev, curr);
                        prev = curr;
                    }
                }
                lengths.push_back(segLen);
                total += segLen;
            }
            if (!(total > 1e-6)) {
                result.push_back(path);
                continue;
            }

            const auto waveOffset = [&](double s) {
                return amplitude * std::sin(2.0 * std::numbers::pi * (frequency * s + phase));
            };
            ShapePath warped;
            bool started = false;
            double run = 0.0;
            for (size_t i = 0; i < segments.size(); ++i) {
                const auto& seg = segments[i];
                const bool isLine = (seg.cp1 == seg.p0 && seg.cp2 == seg.p1);
                const double segLen = lengths[i];
                // Chord normal per segment; ~4px subdivision keeps the sine smooth.
                QPointF chord = seg.p1 - seg.p0;
                const double chordLen = detail::length(chord);
                QPointF normal(0.0, -1.0);
                if (chordLen > 1e-9) {
                    normal = QPointF(-chord.y() / chordLen, chord.x() / chordLen);
                }
                const int steps = segLen <= 1e-9 ? 1
                    : static_cast<int>(std::min(128.0, std::ceil(segLen / 4.0) + 1.0));
                for (int k = (i == 0 ? 0 : 1); k <= steps; ++k) {
                    const double t = static_cast<double>(k) / steps;
                    QPointF pt = isLine ? (seg.p0 + (seg.p1 - seg.p0) * t)
                                        : seg.pointAt(t);
                    const double s = (run + segLen * t) / total;
                    pt += normal * waveOffset(s);
                    if (!started) {
                        warped.moveTo(pt);
                        started = true;
                    } else {
                        warped.lineTo(pt);
                    }
                }
                run += segLen;
            }
            if (path.isClosed()) {
                warped.close();
            }
            result.push_back(warped);
        }

        return result.toStdVector();
    }

signals:
    void amountChanged() W_SIGNAL(amountChanged);
    void frequencyChanged() W_SIGNAL(frequencyChanged);
    void phaseChanged() W_SIGNAL(phaseChanged);

private:
    float amount_ = 8.0f;
    float frequency_ = 1.0f;
    float phase_ = 0.0f;
};

W_OBJECT_IMPL(MergePaths)
W_OBJECT_IMPL(OffsetPaths)
W_OBJECT_IMPL(PuckerBloat)
W_OBJECT_IMPL(Twist)
W_OBJECT_IMPL(RoundedCorners)
W_OBJECT_IMPL(WigglePaths)
W_OBJECT_IMPL(ZigZag)
W_OBJECT_IMPL(HandDrawnWobble)
W_OBJECT_IMPL(WavePaths)

} // namespace ArtifactCore
