module;

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <QString>
#include <QVariant>
#include <QColor>
#include <QPointF>

#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <limits>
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
#include <shared_mutex>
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
module Property.Abstract;

import Core.ArtifactString;
import Script.Expression.Evaluator;
import Script.Expression.Value;
import Script.Engine.Context;
import Math.Interpolate;
import EnvironmentVariable.Expansion;
import Audio.Modulation.Router;





namespace ArtifactCore {

namespace {
    ScriptContext& propertyExpressionAstCache() {
        static ScriptContext context;
        return context;
    }
}

// -----------------------------------------------------------------------
// Conversion Helpers
// -----------------------------------------------------------------------
namespace {
    bool isFiniteVariant(const QVariant& value) {
        if (!value.isValid()) return false;
        const int typeId = value.metaType().id();
        if (typeId == QMetaType::Double || typeId == QMetaType::Float ||
            typeId == QMetaType::Int || typeId == QMetaType::LongLong ||
            typeId == QMetaType::UInt || typeId == QMetaType::ULongLong) {
            return std::isfinite(value.toDouble());
        }
        return true;
    }

    bool isCompatiblePropertyValue(PropertyType type, const QVariant& value) {
        if (!isFiniteVariant(value)) return false;
        switch (type) {
        case PropertyType::Float:
        case PropertyType::Integer:
            return value.canConvert<double>();
        case PropertyType::Boolean:
            return value.metaType().id() == QMetaType::Bool;
        case PropertyType::Color:
            return value.canConvert<QColor>();
        case PropertyType::String:
        case PropertyType::ObjectReference:
            return value.canConvert<QString>();
        case PropertyType::Point2D:
            return value.canConvert<QPointF>();
        }
        return false;
    }

    ExpressionValue qvariantToExpressionValue(const QVariant& v, PropertyType type) {
        if (!v.isValid()) return ExpressionValue();
        switch (type) {
            case PropertyType::Float: return ExpressionValue(v.toDouble());
            case PropertyType::Integer: return ExpressionValue(v.toDouble()); 
            case PropertyType::Boolean: return ExpressionValue(v.toBool() ? 1.0 : 0.0);
            case PropertyType::String: return ExpressionValue(ZeroString(v.toString().toUtf8().constData()));
            case PropertyType::Color: {
                QColor c = v.value<QColor>();
                return ExpressionValue(c.redF(), c.greenF(), c.blueF(), c.alphaF());
            }
            case PropertyType::Point2D: {
                const QPointF point = v.toPointF();
                return ExpressionValue(point.x(), point.y());
            }
            default: return ExpressionValue();
        }
    }

    QVariant expressionValueToQVariant(const ExpressionValue& ev, PropertyType type) {
        switch (type) {
            case PropertyType::Float: return QVariant(ev.asNumber());
            case PropertyType::Integer: return QVariant(static_cast<int>(std::round(ev.asNumber())));
            case PropertyType::Boolean: return QVariant(ev.asNumber() > 0.5);
            case PropertyType::String: {
                const ZeroString text = ev.asZeroString();
                return QVariant(QString::fromUtf8(text.data(), static_cast<int>(text.length())));
            }
            case PropertyType::Color: {
                if (ev.isVector() || ev.isArray()) {
                     return QVariant::fromValue(QColor::fromRgbF(
                         static_cast<float>(ev.x()),
                         static_cast<float>(ev.y()),
                         static_cast<float>(ev.z()),
                         static_cast<float>(ev.length() > 3 ? ev.w() : 1.0)
                     ));
                }
                return QColor(Qt::white);
            }
            default: return QVariant();
        }
    }
}

// -----------------------------------------------------------------------
// Impl
// -----------------------------------------------------------------------
class AbstractProperty::Impl {
public:
    Impl() = default;
    Impl(const Impl& other) {
        std::shared_lock lock(other.m_mutex);
        m_name = other.m_name;
        m_type = other.m_type;
        m_value = other.m_value;
        m_defaultValue = other.m_defaultValue;
        m_minValue = other.m_minValue;
        m_maxValue = other.m_maxValue;
        m_animatable = other.m_animatable;
        m_displayPriority = other.m_displayPriority;
        m_metadata = other.m_metadata;
        m_expression = other.m_expression;
        m_keyFrames = other.m_keyFrames;
        m_envelopes = other.m_envelopes;
        m_externalOverride = other.m_externalOverride;
        m_hasExternalOverride = other.m_hasExternalOverride;
        m_lastError = other.m_lastError;
        m_lastRejectedSignature = other.m_lastRejectedSignature;
        m_consecutiveRejects = other.m_consecutiveRejects;
    }

    QString       m_name;
    PropertyType  m_type           = PropertyType::Float;
    QVariant      m_value;
    QVariant      m_defaultValue;
    QVariant      m_minValue;
    QVariant      m_maxValue;
    bool          m_animatable     = false;
    int           m_displayPriority = 0;          ///< 表示優先度（小さい値が先頭）
    PropertyMetadata m_metadata;

    QString m_expression;
    std::vector<KeyFrame> m_keyFrames;
    std::vector<EnvelopeTrack> m_envelopes;

    QVariant m_externalOverride;
    bool     m_hasExternalOverride = false;
    QString  m_lastError;

    // Rejection spam guard.  Invalid values are re-submitted every frame from
    // render paths (e.g. a solid colour that never satisfies the property
    // type), and the old unconditional std::clog turned that into a
    // synchronous-I/O stall per frame.  Log the first occurrence of a run and
    // then only every kRejectionLogStride-th one, so the signal survives
    // without the flood.
    QString  m_lastRejectedSignature;
    int      m_consecutiveRejects = 0;

    static constexpr int kRejectionLogStride = 100;

    bool noteRejectedValue(const QString &signature) {
        if (m_lastRejectedSignature != signature) {
            m_lastRejectedSignature = signature;
            m_consecutiveRejects = 1;
            return true;
        }
        ++m_consecutiveRejects;
        return m_consecutiveRejects % kRejectionLogStride == 0;
    }

    mutable std::shared_mutex m_mutex;
};

// Constructor / Destructor
// -----------------------------------------------------------------------
AbstractProperty::AbstractProperty()
    : pImpl(new Impl()) {}

AbstractProperty::~AbstractProperty() {
    delete pImpl;
}

// Copy/Move constructors
AbstractProperty::AbstractProperty(const AbstractProperty& other)
    : pImpl(new Impl(*other.pImpl)) {}

AbstractProperty& AbstractProperty::operator=(const AbstractProperty& other) {
    if (this != &other) {
        delete pImpl;
        pImpl = new Impl(*other.pImpl);
    }
    return *this;
}

AbstractProperty::AbstractProperty(AbstractProperty&& other) noexcept
    : pImpl(other.pImpl) {
    other.pImpl = nullptr;
}

AbstractProperty& AbstractProperty::operator=(AbstractProperty&& other) noexcept {
    if (this != &other) {
        delete pImpl;
        pImpl = other.pImpl;
        other.pImpl = nullptr;
    }
    return *this;
}

// -----------------------------------------------------------------------
// Getters
// -----------------------------------------------------------------------
QString AbstractProperty::getName() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_name;
}

PropertyType AbstractProperty::getType() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_type;
}

QVariant AbstractProperty::getValue() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_value;
}

QVariant AbstractProperty::getDefaultValue() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_defaultValue;
}

QVariant AbstractProperty::getMinValue() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_minValue;
}

QVariant AbstractProperty::getMaxValue() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_maxValue;
}

QString AbstractProperty::lastError() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_lastError;
}

void AbstractProperty::clearLastError() {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_lastError.clear();
}

bool AbstractProperty::isAnimatable() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_animatable;
}

QColor AbstractProperty::getColorValue() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_value.value<QColor>();
}

PropertyMetadata AbstractProperty::metadata() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_metadata;
}

// -----------------------------------------------------------------------
// Setters
// -----------------------------------------------------------------------
void AbstractProperty::setName(const QString& name) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_name = name;
}

void AbstractProperty::setType(PropertyType type) {
    std::unique_lock lock(pImpl->m_mutex);
    if (pImpl->m_type != type) {
        pImpl->m_type = type;
        pImpl->m_keyFrames.clear();
    }
}

void AbstractProperty::setValue(const QVariant& value) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_lastError.clear();
    if (!isCompatiblePropertyValue(pImpl->m_type, value)) {
        pImpl->m_lastError = QStringLiteral("Incompatible or non-finite property value");
        // The same bad value can be re-submitted every frame from a render
        // path.  Only the first of a run (and then every hundredth) reaches
        // std::clog so the diagnostic survives without a synchronous-I/O
        // stall per frame.
        if (pImpl->noteRejectedValue(
                QStringLiteral("%1|%2|%3")
                    .arg(pImpl->m_name)
                    .arg(static_cast<int>(pImpl->m_type))
                    .arg(value.typeId()))) {
            std::clog << "[AbstractProperty] rejected incompatible or non-finite value for '"
                      << pImpl->m_name.toStdString() << "' (repeat "
                      << pImpl->m_consecutiveRejects << ")\n";
        }
        return;
    }
    pImpl->m_value = value;
    clampValue();
}

void AbstractProperty::setDefaultValue(const QVariant& value) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_defaultValue = value;
}

void AbstractProperty::setMinValue(const QVariant& value) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_minValue = value;
}

void AbstractProperty::setMaxValue(const QVariant& value) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_maxValue = value;
}

void AbstractProperty::setAnimatable(bool animatable) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_animatable = animatable;
}

void AbstractProperty::setColorValue(const QColor& color) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_value = QVariant::fromValue(color);
}

void AbstractProperty::setMetadata(const PropertyMetadata& metadata) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata = metadata;
}

void AbstractProperty::setDisplayLabel(const QString& label) {
    pImpl->m_metadata.displayLabel = label;
}

void AbstractProperty::setUnit(const QString& unit) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.unit = unit;
}

void AbstractProperty::setTooltip(const QString& tooltip) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.tooltip = tooltip;
}

void AbstractProperty::setInlineHelp(const QString& help) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.inlineHelp = help;
}

void AbstractProperty::setWhatsThis(const QString& text) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.whatsThis = text;
}

void AbstractProperty::setStep(const QVariant& step) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.step = step;
}

void AbstractProperty::setHardRange(const QVariant& minValue, const QVariant& maxValue) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.hardMin = minValue;
    pImpl->m_metadata.hardMax = maxValue;
}

void AbstractProperty::setSoftRange(const QVariant& minValue, const QVariant& maxValue) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_metadata.softMin = minValue;
    pImpl->m_metadata.softMax = maxValue;
}

// -----------------------------------------------------------------------
// 表示優先度
// -----------------------------------------------------------------------
void AbstractProperty::setDisplayPriority(int priority) {
    pImpl->m_displayPriority = priority;
}

int AbstractProperty::displayPriority() const {
    return pImpl->m_displayPriority;
}

// -----------------------------------------------------------------------
// Expression support
// -----------------------------------------------------------------------
void AbstractProperty::setExpression(const QString& expression) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_expression = expression;
}

QString AbstractProperty::getExpression() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_expression;
}

bool AbstractProperty::hasExpression() const {
    std::shared_lock lock(pImpl->m_mutex);
    return !pImpl->m_expression.isEmpty();
}

QVariant AbstractProperty::evaluateValue(const RationalTime& time, ExpressionEvaluator* evaluator,
                                         std::optional<int> layerIndex,
                                         const void* modulationRouter,
                                         std::string_view modulationTargetPath) const {
    {
        std::shared_lock lock(pImpl->m_mutex);
        if (pImpl->m_hasExternalOverride) {
            return pImpl->m_externalOverride;
        }
    }

    QVariant baseValue = interpolateValue(time);
    std::vector<EnvelopeTrack> envelopes;
    PropertyType propertyType;
    QVariant defaultValue;
    QVariant minValue;
    QVariant maxValue;
    QString propertyName;
    QString expression;
    std::vector<KeyFrame> keyframes;
    {
        std::shared_lock lock(pImpl->m_mutex);
        envelopes = pImpl->m_envelopes;
        keyframes = pImpl->m_keyFrames;
        propertyType = pImpl->m_type;
        defaultValue = pImpl->m_defaultValue;
        minValue = pImpl->m_minValue;
        maxValue = pImpl->m_maxValue;
        propertyName = pImpl->m_name;
        expression = pImpl->m_expression;
    }
    for (const auto& envelope : envelopes) {
        if (!envelope.enabled) {
            continue;
        }
        if (!envelope.targetPropertyPath.isEmpty() && envelope.targetPropertyPath != propertyName) {
            continue;
        }

        const double t = time.toDouble();
        const double start = envelope.startTime.toDouble();
        const double end = envelope.endTime.toDouble();

        double alpha = 0.0;
        if (end > start) {
            switch (envelope.scope) {
            case EnvelopeScope::Absolute:
            case EnvelopeScope::Entry:
                alpha = std::clamp((t - start) / (end - start), 0.0, 1.0);
                break;
            case EnvelopeScope::Exit:
                alpha = std::clamp((end - t) / (end - start), 0.0, 1.0);
                break;
            }
        } else {
            switch (envelope.scope) {
            case EnvelopeScope::Absolute:
            case EnvelopeScope::Entry:
                alpha = t >= start ? 1.0 : 0.0;
                break;
            case EnvelopeScope::Exit:
                alpha = t <= start ? 1.0 : 0.0;
                break;
            }
        }

        const double strength = std::clamp(envelope.strength, 0.0, 1.0);
        const double factor = std::clamp(alpha * strength, 0.0, 1.0);

        switch (envelope.mode) {
        case EnvelopeMode::Override:
            if (propertyType == PropertyType::Float || propertyType == PropertyType::Integer) {
                const double startValue = defaultValue.isValid() ? defaultValue.toDouble() : baseValue.toDouble();
                const double current = baseValue.toDouble();
                baseValue = QVariant(startValue + (current - startValue) * (1.0 - factor));
            }
            break;
        case EnvelopeMode::Add:
            if (propertyType == PropertyType::Float) {
                baseValue = QVariant(baseValue.toDouble() + factor);
            } else if (propertyType == PropertyType::Integer) {
                baseValue = QVariant(baseValue.toInt() + static_cast<int>(std::round(factor)));
            }
            break;
        case EnvelopeMode::Multiply:
            if (propertyType == PropertyType::Float) {
                baseValue = QVariant(baseValue.toDouble() * (1.0 - factor + factor * strength));
            } else if (propertyType == PropertyType::Integer) {
                baseValue = QVariant(static_cast<int>(std::round(baseValue.toInt() * (1.0 - factor + factor * strength))));
            }
            break;
        }
    }
    QVariant evaluatedValue = baseValue;
    if (evaluator && !expression.isEmpty()) {
        try {
            // AE-like context injection
            const double frameRate = static_cast<double>(time.scale());
            evaluator->setFrameRate(frameRate);
            evaluator->setVariable("value", qvariantToExpressionValue(baseValue, propertyType));
            evaluator->setVariable("time", ExpressionValue(time.toDouble()));
            evaluator->setVariable("frameRate", ExpressionValue(frameRate));
            if (layerIndex.has_value()) {
                evaluator->setVariable("index", ExpressionValue(static_cast<double>(*layerIndex)));
            }

            // Provide the keyframe context consumed by AE-style loop functions.
            // Keep this as evaluator variables so the expression API remains
            // independent from AbstractProperty's concrete storage.
            std::vector<ExpressionValue> loopKeyframes;
            loopKeyframes.reserve(keyframes.size());
            for (const auto& keyframe : keyframes) {
                std::map<std::string, ExpressionValue> entry;
                entry.emplace("time", ExpressionValue(keyframe.time.toDouble()));
                entry.emplace("value", qvariantToExpressionValue(keyframe.value, propertyType));
                loopKeyframes.emplace_back(ExpressionValue(entry));
            }
            evaluator->setVariable("keyframes", ExpressionValue(loopKeyframes));

            const std::string expressionUtf8 = expression.toStdString();
            const auto ast = propertyExpressionAstCache().getOrParseAST(expressionUtf8);
            ExpressionValue result = ast
                ? evaluator->evaluateAST(ast)
                : evaluator->evaluate(ZeroString(expression.toUtf8().constData()));
            if (!evaluator->hasError()) {
                QVariant expressionResult = expressionValueToQVariant(result, propertyType);
                if (propertyType == PropertyType::String
                    && containsExpansionMarker(expressionResult.toString())) {
                    ExpansionContext expansionContext;
                    expansionContext.frame = time.toDouble() * frameRate;
                    expansionContext.fps = frameRate;
                    expressionResult = QString(
                        expandTokens(expressionResult.toString(), expansionContext));
                }
                evaluatedValue = expressionResult;
            } else {
                // If error, return baseValue as fallback
                std::cerr << "Expression error in property " << propertyName.toUtf8().constData()
                          << ": " << evaluator->getError() << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "Expression exception in property " << propertyName.toUtf8().constData()
                      << ": " << e.what() << std::endl;
        }
    }
    // String プロパティのトークン展開 ($VAR / ${VAR} / $F4)。
    // 式が無い静的文字列でも評価時に展開される (Houdini 方式)。
    // ガードは $ の包含チェックのみで、マーカーなし文字列のコストはゼロ。
    if (propertyType == PropertyType::String && containsExpansionMarker(evaluatedValue.toString())) {
        ExpansionContext expansionContext;
        expansionContext.frame = time.toDouble() * static_cast<double>(time.scale());
        expansionContext.fps = static_cast<double>(time.scale());
        return QString(expandTokens(evaluatedValue.toString(), expansionContext));
    }
    const auto* router = static_cast<const Audio::Modulation::ModulationRouter*>(
        modulationRouter);
    if (!router || modulationTargetPath.empty() ||
        (propertyType != PropertyType::Float && propertyType != PropertyType::Integer)) {
        return evaluatedValue;
    }

    const auto targetId = Audio::Modulation::modulationTargetId(modulationTargetPath);
    const double modulated = static_cast<double>(router->targetValue(
        targetId, static_cast<float>(evaluatedValue.toDouble())));
    if (!std::isfinite(modulated)) {
        return evaluatedValue;
    }
    if (propertyType == PropertyType::Float) {
        double clamped = modulated;
        if (minValue.isValid()) clamped = std::max(clamped, minValue.toDouble());
        if (maxValue.isValid()) clamped = std::min(clamped, maxValue.toDouble());
        return QVariant(clamped);
    }
    double clamped = std::clamp(modulated,
        static_cast<double>(std::numeric_limits<int>::lowest()),
        static_cast<double>(std::numeric_limits<int>::max()));
    if (minValue.isValid()) clamped = std::max(clamped, static_cast<double>(minValue.toInt()));
    if (maxValue.isValid()) clamped = std::min(clamped, static_cast<double>(maxValue.toInt()));
    return QVariant(static_cast<int>(std::round(clamped)));
}

void AbstractProperty::addEnvelope(const EnvelopeTrack& envelope) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_envelopes.push_back(envelope);
}

void AbstractProperty::addEnvelopePreset(const EnvelopePreset& preset) {
    std::unique_lock lock(pImpl->m_mutex);
    for (const auto& track : preset.tracks) {
        EnvelopeTrack applied = track;
        if (!preset.targetPropertyPath.isEmpty() && applied.targetPropertyPath.isEmpty()) {
            applied.targetPropertyPath = preset.targetPropertyPath;
        }
        pImpl->m_envelopes.push_back(applied);
    }
}

void AbstractProperty::clearEnvelopes() {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_envelopes.clear();
}

std::vector<EnvelopeTrack> AbstractProperty::getEnvelopes() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_envelopes;
}

bool AbstractProperty::hasEnvelopes() const {
    std::shared_lock lock(pImpl->m_mutex);
    return !pImpl->m_envelopes.empty();
}

// -----------------------------------------------------------------------
// KeyFrame operations
// -----------------------------------------------------------------------
namespace {
bool sameKeyFrameTime(const RationalTime& lhs, const RationalTime& rhs) {
    return lhs == rhs;
}

bool keyFrameTimeLess(const RationalTime& lhs, const RationalTime& rhs) {
    return lhs < rhs;
}

// AE-style roving for evaluation: spread each maximal run of roving keys
// evenly between its fixed neighbours. Runs touching either end keep
// authored times (nothing to distribute against). Returns per-key effective
// times in key order; the result stays non-decreasing so binary search and
// sorting invariants hold.
std::vector<RationalTime> effectiveRovingTimes(const std::vector<KeyFrame>& keys) {
    std::vector<RationalTime> times;
    times.reserve(keys.size());
    for (const auto& kf : keys) times.push_back(kf.time);
    for (size_t i = 0; i < keys.size();) {
        if (!keys[i].roving) { ++i; continue; }
        const size_t runBegin = i;
        while (i < keys.size() && keys[i].roving) ++i;
        const size_t runEnd = i;
        const bool hasLeft = runBegin > 0 && !keys[runBegin - 1].roving;
        const bool hasRight = runEnd < keys.size() && !keys[runEnd].roving;
        if (!hasLeft || !hasRight) continue;
        const int64_t scale = std::max<int64_t>(1, times[runBegin - 1].scale());
        const int64_t v0 = times[runBegin - 1].rescaledTo(scale);
        const int64_t v1 = times[runEnd].rescaledTo(scale);
        if (v1 <= v0) continue;
        const size_t n = runEnd - runBegin;
        for (size_t k = 0; k < n; ++k) {
            const double placed = static_cast<double>(v0) +
                (static_cast<double>(v1 - v0) * static_cast<double>(k + 1)) /
                static_cast<double>(n + 1);
            times[runBegin + k] =
                RationalTime(static_cast<int64_t>(std::llround(placed)), scale);
        }
    }
    return times;
}

std::vector<KeyFrame> keyFramesWithEffectiveRovingTimes(
    const std::vector<KeyFrame>& keys) {
    std::vector<KeyFrame> adjusted = keys;
    const std::vector<RationalTime> times = effectiveRovingTimes(keys);
    for (size_t i = 0; i < adjusted.size() && i < times.size(); ++i) {
        adjusted[i].time = times[i];
    }
    return adjusted;
}

void normalizeKeyFrames(std::vector<KeyFrame>& keyFrames) {
    std::sort(keyFrames.begin(), keyFrames.end(),
        [](const KeyFrame& a, const KeyFrame& b) {
            return keyFrameTimeLess(a.time, b.time);
        });
    keyFrames.erase(
        std::unique(keyFrames.begin(), keyFrames.end(),
            [](const KeyFrame& lhs, const KeyFrame& rhs) {
                return sameKeyFrameTime(lhs.time, rhs.time);
            }),
        keyFrames.end());
}
}

void AbstractProperty::addKeyFrame(const RationalTime& time, const QVariant& value) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_lastError.clear();
    if (!isCompatiblePropertyValue(pImpl->m_type, value)) {
        pImpl->m_lastError = QStringLiteral("Invalid or non-finite keyframe value");
        return;
    }

    // A value edit must not reset the existing key's interpolation or metadata.
    // Keep lookup and update under the same lock as insertion.
    auto it = std::lower_bound(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(), time,
        [](const KeyFrame& kf, const RationalTime& t) { return keyFrameTimeLess(kf.time, t); });
    if (it != pImpl->m_keyFrames.end() && sameKeyFrameTime(it->time, time)) {
        it->value = value;
        return;
    }

    KeyFrame kf;
    kf.time = time;
    kf.value = value;
    pImpl->m_keyFrames.insert(it, std::move(kf));
}

void AbstractProperty::addKeyFrame(const RationalTime& time, const QVariant& value, InterpolationType interpolation) {
    addKeyFrame(time, value, interpolation, 0.42f, 0.0f, 0.58f, 1.0f);
}

void AbstractProperty::addKeyFrame(const RationalTime& time, const QVariant& value, InterpolationType interpolation,
                                    float cp1_x, float cp1_y, float cp2_x, float cp2_y) {
    addKeyFrame(time, value, interpolation, cp1_x, cp1_y, cp2_x, cp2_y, false);
}

void AbstractProperty::addKeyFrame(const RationalTime& time, const QVariant& value, InterpolationType interpolation,
                                    float cp1_x, float cp1_y, float cp2_x, float cp2_y, bool roving) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_lastError.clear();
    if (!isCompatiblePropertyValue(pImpl->m_type, value) ||
        !std::isfinite(cp1_x) || !std::isfinite(cp1_y) ||
        !std::isfinite(cp2_x) || !std::isfinite(cp2_y)) {
        pImpl->m_lastError = QStringLiteral("Invalid or non-finite keyframe value");
        if (pImpl->noteRejectedValue(
                QStringLiteral("keyframe|%1|%2|%3")
                    .arg(pImpl->m_name)
                    .arg(static_cast<int>(pImpl->m_type))
                    .arg(value.typeId()))) {
            std::clog << "[AbstractProperty] rejected invalid keyframe for '"
                      << pImpl->m_name.toStdString() << "' (repeat "
                      << pImpl->m_consecutiveRejects << ")\n";
        }
        return;
    }
    for (auto& kf : pImpl->m_keyFrames) {
        if (sameKeyFrameTime(kf.time, time)) {
            kf.value = value;
            kf.interpolation = interpolation;
            kf.cp1_x = cp1_x;
            kf.cp1_y = cp1_y;
            kf.cp2_x = cp2_x;
            kf.cp2_y = cp2_y;
            kf.roving = roving;
            return;
        }
    }
    KeyFrame kf;
    kf.time = time;
    kf.value = value;
    kf.interpolation = interpolation;
    kf.cp1_x = cp1_x;
    kf.cp1_y = cp1_y;
    kf.cp2_x = cp2_x;
    kf.cp2_y = cp2_y;
    kf.roving = roving;
    kf.anchor = KeyFrame::Anchor::Absolute;
    kf.colorLabel = KeyFrame::ColorLabel::None;
    pImpl->m_keyFrames.push_back(kf);
    normalizeKeyFrames(pImpl->m_keyFrames);
}

void AbstractProperty::setKeyFrameAnchorAt(const RationalTime& time, KeyFrame::Anchor anchor) {
    std::unique_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    if (it != pImpl->m_keyFrames.end()) {
        it->anchor = anchor;
    }
}

KeyFrame::Anchor AbstractProperty::getKeyFrameAnchorAt(const RationalTime& time) const {
    std::shared_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    return it != pImpl->m_keyFrames.end() ? it->anchor : KeyFrame::Anchor::Absolute;
}

void AbstractProperty::setKeyFrameColorLabelAt(const RationalTime& time,
                                               KeyFrame::ColorLabel label) {
    std::unique_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    if (it != pImpl->m_keyFrames.end()) {
        it->colorLabel = label;
    }
}

KeyFrame::ColorLabel AbstractProperty::getKeyFrameColorLabelAt(
    const RationalTime& time) const {
    std::shared_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    return it != pImpl->m_keyFrames.end() ? it->colorLabel : KeyFrame::ColorLabel::None;
}

void AbstractProperty::setKeyFrameSoftAt(const RationalTime& time, bool soft) {
    std::unique_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    if (it != pImpl->m_keyFrames.end()) it->soft = soft;
}

bool AbstractProperty::isKeyFrameSoftAt(const RationalTime& time) const {
    std::shared_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    return it != pImpl->m_keyFrames.end() && it->soft;
}

void AbstractProperty::retimeKeyFramesForLayerPointChange(const RationalTime& oldInPoint,
                                                          const RationalTime& oldOutPoint,
                                                          const RationalTime& newInPoint,
                                                          const RationalTime& newOutPoint) {
    std::unique_lock lock(pImpl->m_mutex);
    const double oldIn = oldInPoint.toDouble();
    const double oldOut = oldOutPoint.toDouble();
    const double newIn = newInPoint.toDouble();
    const double newOut = newOutPoint.toDouble();
    const double oldSpan = oldOut - oldIn;
    const double newSpan = newOut - newIn;

    pImpl->m_lastError.clear();
    if (oldInPoint == newInPoint && oldOutPoint == newOutPoint) return;
    if (std::none_of(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
            [](const KeyFrame& kf) { return kf.anchor != KeyFrame::Anchor::Absolute; })) return;

    // Cold editing path only: stage changes so collisions never delete keys and
    // failure leaves every original key (including metadata) untouched.
    auto retimed = pImpl->m_keyFrames;
    for (auto& kf : retimed) {
        if (kf.anchor == KeyFrame::Anchor::Absolute) continue;
        const double t = kf.time.toDouble();
        double newTime = t;
        switch (kf.anchor) {
        case KeyFrame::Anchor::Absolute:
            continue;
        case KeyFrame::Anchor::LockToIn:
            if (oldInPoint == newInPoint) continue;
            newTime = newIn + (t - oldIn);
            break;
        case KeyFrame::Anchor::LockToOut:
            if (oldOutPoint == newOutPoint) continue;
            newTime = newOut + (t - oldOut);
            break;
        case KeyFrame::Anchor::StretchWithLayer:
            if (std::abs(oldSpan) <= 1e-12) continue;
            newTime = newIn + ((t - oldIn) / oldSpan) * newSpan;
            break;
        default:
            pImpl->m_lastError = QStringLiteral("Invalid keyframe anchor during retime");
            return;
        }
        const int64_t targetScale = std::max<int64_t>(1, newInPoint.scale());
        const double rounded = std::round(newTime * static_cast<double>(targetScale));
        // The upper bound is exclusive: double(INT64_MAX) rounds up to 2^63.
        const double upperBound = -static_cast<double>(std::numeric_limits<int64_t>::lowest());
        if (!std::isfinite(rounded) || rounded < -upperBound || rounded >= upperBound) {
            pImpl->m_lastError = QStringLiteral("Keyframe retime exceeds the supported time range");
            return;
        }
        kf.time = RationalTime(static_cast<int64_t>(rounded), targetScale);
    }

    std::sort(retimed.begin(), retimed.end(),
        [](const KeyFrame& a, const KeyFrame& b) { return keyFrameTimeLess(a.time, b.time); });
    if (std::adjacent_find(retimed.begin(), retimed.end(),
            [](const KeyFrame& a, const KeyFrame& b) { return sameKeyFrameTime(a.time, b.time); })
        != retimed.end()) {
        pImpl->m_lastError = QStringLiteral("Keyframe retime would merge distinct keys");
        return;
    }
    pImpl->m_keyFrames.swap(retimed);
}

void AbstractProperty::removeKeyFrame(const RationalTime& time) {
    std::unique_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    if (it != pImpl->m_keyFrames.end()) {
        pImpl->m_keyFrames.erase(it);
        normalizeKeyFrames(pImpl->m_keyFrames);
    }
}

void AbstractProperty::clearKeyFrames() {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_keyFrames.clear();
}

std::vector<KeyFrame> AbstractProperty::getKeyFrames() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_keyFrames;
}

bool AbstractProperty::hasKeyFrames() const {
    std::shared_lock lock(pImpl->m_mutex);
    return !pImpl->m_keyFrames.empty();
}

std::size_t AbstractProperty::keyFrameCount() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_keyFrames.size();
}

bool AbstractProperty::keyFrameInterpolationSegment(
    const RationalTime& time, KeyFrameInterpolationSegment& segment) const {
    std::shared_lock lock(pImpl->m_mutex);
    const auto& keys = pImpl->m_keyFrames;
    if (keys.size() < 2 ||
        std::any_of(keys.begin(), keys.end(),
                    [](const KeyFrame& key) { return key.roving; })) {
        return false;
    }
    auto right = std::lower_bound(
        keys.begin(), keys.end(), time,
        [](const KeyFrame& key, const RationalTime& target) {
            return keyFrameTimeLess(key.time, target);
        });
    if (right == keys.end()) {
        return false;
    }
    auto left = right;
    if (sameKeyFrameTime(right->time, time)) {
        if (right + 1 == keys.end()) {
            return false;
        }
        ++right;
    } else {
        if (right == keys.begin()) {
            return false;
        }
        --left;
    }

    const double startTime = left->time.toDouble();
    const double endTime = right->time.toDouble();
    const double duration = endTime - startTime;
    if (!(duration > 0.0) || !std::isfinite(duration)) {
        return false;
    }

    segment = {};
    segment.startValue = left->value;
    segment.endValue = right->value;
    segment.interpolation = left->interpolation;
    segment.duration = duration;
    segment.cp1_x = left->cp1_x;
    segment.cp1_y = left->cp1_y;
    segment.cp2_x = left->cp2_x;
    segment.cp2_y = left->cp2_y;
    segment.alpha = static_cast<float>(std::clamp(
        (time.toDouble() - startTime) / duration, 0.0, 1.0));

    if (left != keys.begin()) {
        segment.previousValue = (left - 1)->value;
        const double beforeTime = (left - 1)->time.toDouble();
        segment.beforeSpan = endTime - beforeTime;
    } else {
        segment.previousValue = left->value;
    }
    if (right + 1 != keys.end()) {
        segment.nextValue = (right + 1)->value;
        const double afterTime = (right + 1)->time.toDouble();
        segment.afterSpan = afterTime - startTime;
    } else {
        segment.nextValue = right->value;
    }
    return true;
}

bool AbstractProperty::keyFrameBoundaryValue(
    const RationalTime& time, QVariant& value) const {
    std::shared_lock lock(pImpl->m_mutex);
    const auto& keys = pImpl->m_keyFrames;
    if (keys.size() < 2 ||
        std::any_of(keys.begin(), keys.end(),
                    [](const KeyFrame& key) { return key.roving; })) {
        return false;
    }
    if (keyFrameTimeLess(time, keys.front().time)) {
        value = keys.front().value;
        return true;
    }
    if (!keyFrameTimeLess(time, keys.back().time)) {
        value = keys.back().value;
        return true;
    }
    return false;
}

bool AbstractProperty::hasKeyFrameAt(const RationalTime& time) const {
    std::shared_lock lock(pImpl->m_mutex);
    const auto& keys = pImpl->m_keyFrames;
    const auto key = std::lower_bound(
        keys.begin(), keys.end(), time,
        [](const KeyFrame& frame, const RationalTime& target) {
            return keyFrameTimeLess(frame.time, target);
        });
    return key != keys.end() && sameKeyFrameTime(key->time, time);
}

bool AbstractProperty::keyFrameValueAt(const RationalTime& time,
                                       QVariant& value) const {
    std::shared_lock lock(pImpl->m_mutex);
    const auto& keys = pImpl->m_keyFrames;
    const auto key = std::lower_bound(
        keys.begin(), keys.end(), time,
        [](const KeyFrame& frame, const RationalTime& target) {
            return keyFrameTimeLess(frame.time, target);
        });
    if (key == keys.end() || !sameKeyFrameTime(key->time, time)) {
        return false;
    }
    value = key->value;
    return true;
}

bool AbstractProperty::setKeyFrameRovingAt(const RationalTime& time, bool roving) {
    std::unique_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    if (it == pImpl->m_keyFrames.end()) {
        return false;
    }
    it->roving = roving;
    return true;
}

bool AbstractProperty::getKeyFrameRovingAt(const RationalTime& time) const {
    std::shared_lock lock(pImpl->m_mutex);
    auto it = std::find_if(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
        [&time](const KeyFrame& kf) { return sameKeyFrameTime(kf.time, time); });
    if (it == pImpl->m_keyFrames.end()) {
        return false;
    }
    return it->roving;
}

QVariant AbstractProperty::interpolateValue(const RationalTime& time) const {
    std::shared_lock lock(pImpl->m_mutex);
    if (pImpl->m_keyFrames.empty()) {
        return pImpl->m_value;
    }
    if (pImpl->m_keyFrames.size() == 1) {
        return pImpl->m_keyFrames.front().value;
    }

    // String channels use held values between keys. Preserve that behavior
    // without copying the complete key array on every evaluation. Roving keys
    // keep the general adjusted-time path below.
    if (pImpl->m_type == PropertyType::String &&
        std::none_of(pImpl->m_keyFrames.begin(), pImpl->m_keyFrames.end(),
                     [](const KeyFrame& key) { return key.roving; })) {
        const auto& keys = pImpl->m_keyFrames;
        if (time <= keys.front().time) {
            return keys.front().value;
        }
        if (time >= keys.back().time) {
            return keys.back().value;
        }
        const auto next = std::lower_bound(
            keys.begin(), keys.end(), time,
            [](const KeyFrame& key, const RationalTime& target) {
                return keyFrameTimeLess(key.time, target);
            });
        if (next != keys.end() && sameKeyFrameTime(next->time, time)) {
            return next->value;
        }
        return next == keys.begin() ? keys.front().value : (next - 1)->value;
    }

    // Evaluate on roving-adjusted times. Markers, selection, and persistence
    // keep authored times; only the curve moves.
    const std::vector<KeyFrame> keys =
        keyFramesWithEffectiveRovingTimes(pImpl->m_keyFrames);

    if (time <= keys.front().time) {
        return keys.front().value;
    }
    if (time >= keys.back().time) {
        return keys.back().value;
    }

    // Resolve exact keys using rational comparison before converting to double.
    // In particular, Hold owns [key.time, next.time), not the next key itself.
    const auto exact = std::lower_bound(keys.begin(), keys.end(), time,
        [](const KeyFrame& kf, const RationalTime& t) { return keyFrameTimeLess(kf.time, t); });
    if (exact != keys.end() && sameKeyFrameTime(exact->time, time)) {
        return exact->value;
    }

    const double targetTime = time.toDouble();

    if (pImpl->m_type == PropertyType::Float) {
        KeyframeInterpolator<float> interp;
        for (const auto& kf : keys) {
            typename KeyframeInterpolator<float>::KeyframeEntry entry;
            entry.time = kf.time.toDouble();
            entry.value = kf.value.toFloat();
            entry.type = kf.interpolation;
            entry.cp1_x = kf.cp1_x;
            entry.cp1_y = kf.cp1_y;
            entry.cp2_x = kf.cp2_x;
            entry.cp2_y = kf.cp2_y;
            interp.addKeyframe(entry);
        }
        return QVariant(interp.evaluate(targetTime));
    }

    if (pImpl->m_type == PropertyType::Integer) {
        KeyframeInterpolator<float> interp;
        for (const auto& kf : keys) {
            typename KeyframeInterpolator<float>::KeyframeEntry entry;
            entry.time = kf.time.toDouble();
            entry.value = static_cast<float>(kf.value.toInt());
            entry.type = kf.interpolation;
            entry.cp1_x = kf.cp1_x;
            entry.cp1_y = kf.cp1_y;
            entry.cp2_x = kf.cp2_x;
            entry.cp2_y = kf.cp2_y;
            interp.addKeyframe(entry);
        }
        return QVariant(static_cast<int>(std::round(interp.evaluate(targetTime))));
    }

    if (pImpl->m_type == PropertyType::Color) {
        // Route every channel through KeyframeInterpolator so CatmullRom /
        // Hermite use neighbours exactly like Float does. Invalid colours
        // contribute 0 to neighbour math; a segment whose own endpoint is
        // invalid keeps the kf1.value fallback below.
        KeyframeInterpolator<float> channel[4];
        for (const auto& kf : keys) {
            const QColor c = kf.value.value<QColor>();
            const float v[4] = {c.isValid() ? c.redF() : 0.0f,
                                c.isValid() ? c.greenF() : 0.0f,
                                c.isValid() ? c.blueF() : 0.0f,
                                c.isValid() ? c.alphaF() : 0.0f};
            for (int ch = 0; ch < 4; ++ch) {
                typename KeyframeInterpolator<float>::KeyframeEntry entry;
                entry.time = kf.time.toDouble();
                entry.value = v[ch];
                entry.type = kf.interpolation;
                entry.cp1_x = kf.cp1_x;
                entry.cp1_y = kf.cp1_y;
                entry.cp2_x = kf.cp2_x;
                entry.cp2_y = kf.cp2_y;
                channel[ch].addKeyframe(entry);
            }
        }

        for (size_t i = 0; i + 1 < keys.size(); ++i) {
            const auto& kf1 = keys[i];
            const auto& kf2 = keys[i + 1];
            if (time >= kf1.time && time <= kf2.time) {
                if (kf1.interpolation == InterpolationType::Constant) {
                    return kf1.value;
                }
                const QColor start = kf1.value.value<QColor>();
                const QColor end = kf2.value.value<QColor>();
                if (!start.isValid() || !end.isValid()) {
                    return kf1.value;
                }
                const double duration = kf2.time.toDouble() - kf1.time.toDouble();
                if (duration <= 0.0) {
                    return kf1.value;
                }
                return QVariant::fromValue(QColor::fromRgbF(
                    channel[0].evaluate(targetTime),
                    channel[1].evaluate(targetTime),
                    channel[2].evaluate(targetTime),
                    channel[3].evaluate(targetTime)));
            }
        }
        return pImpl->m_value;
    }

    for (size_t i = 0; i + 1 < keys.size(); ++i) {
        const auto& kf1 = keys[i];
        const auto& kf2 = keys[i + 1];
        if (time >= kf1.time && time <= kf2.time) {
            if (kf1.interpolation == InterpolationType::Constant) {
                return kf1.value;
            }
            return kf1.value;
        }
    }
    return pImpl->m_value;
}

// -----------------------------------------------------------------------
// Validation
// -----------------------------------------------------------------------
void AbstractProperty::clampValue() {
    if (!pImpl->m_minValue.isValid() && !pImpl->m_maxValue.isValid()) return;

    if (pImpl->m_type == PropertyType::Float) {
        double val = pImpl->m_value.toDouble();
        if (pImpl->m_minValue.isValid()) val = std::max(val, pImpl->m_minValue.toDouble());
        if (pImpl->m_maxValue.isValid()) val = std::min(val, pImpl->m_maxValue.toDouble());
        pImpl->m_value = QVariant(val);
    } else if (pImpl->m_type == PropertyType::Integer) {
        int val = pImpl->m_value.toInt();
        if (pImpl->m_minValue.isValid()) val = std::max(val, pImpl->m_minValue.toInt());
        if (pImpl->m_maxValue.isValid()) val = std::min(val, pImpl->m_maxValue.toInt());
        pImpl->m_value = QVariant(val);
    }
}

bool AbstractProperty::isValueInRange(const QVariant& value) const {
    if (pImpl->m_type == PropertyType::Float) {
        double val = value.toDouble();
        if (pImpl->m_minValue.isValid() && val < pImpl->m_minValue.toDouble()) return false;
        if (pImpl->m_maxValue.isValid() && val > pImpl->m_maxValue.toDouble()) return false;
        return true;
    }
    if (pImpl->m_type == PropertyType::Integer) {
        int val = value.toInt();
        if (pImpl->m_minValue.isValid() && val < pImpl->m_minValue.toInt()) return false;
        if (pImpl->m_maxValue.isValid() && val > pImpl->m_maxValue.toInt()) return false;
        return true;
    }
    return true;
}

void AbstractProperty::setExternalOverride(const QVariant& value) {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_externalOverride = value;
    pImpl->m_hasExternalOverride = true;
}

void AbstractProperty::clearExternalOverride() {
    std::unique_lock lock(pImpl->m_mutex);
    pImpl->m_hasExternalOverride = false;
    pImpl->m_externalOverride = QVariant();
}

bool AbstractProperty::hasExternalOverride() const {
    std::shared_lock lock(pImpl->m_mutex);
    return pImpl->m_hasExternalOverride;
}

void AbstractProperty::setExternalNormalizedValue(double normalized) {
    if (pImpl->m_type == PropertyType::Float) {
        double min = pImpl->m_minValue.isValid() ? pImpl->m_minValue.toDouble() : 0.0;
        double max = pImpl->m_maxValue.isValid() ? pImpl->m_maxValue.toDouble() : 1.0;
        
        // Use soft range if available, as it's often more appropriate for controllers
        if (pImpl->m_metadata.softMin.isValid() && pImpl->m_metadata.softMax.isValid()) {
            min = pImpl->m_metadata.softMin.toDouble();
            max = pImpl->m_metadata.softMax.toDouble();
        }
        
        setExternalOverride(min + (max - min) * normalized);
    } else if (pImpl->m_type == PropertyType::Integer) {
        int min = pImpl->m_minValue.isValid() ? pImpl->m_minValue.toInt() : 0;
        int max = pImpl->m_maxValue.isValid() ? pImpl->m_maxValue.toInt() : 100;
        setExternalOverride(static_cast<int>(std::round(min + (max - min) * normalized)));
    } else if (pImpl->m_type == PropertyType::Boolean) {
        setExternalOverride(normalized > 0.5);
    }
}

EnvelopeTrack EnvelopeTrack::makeAbsolute(QString targetPropertyPath,
                                          RationalTime startTime,
                                          RationalTime endTime,
                                          EnvelopeMode mode,
                                          double strength)
{
    EnvelopeTrack track;
    track.targetPropertyPath = std::move(targetPropertyPath);
    track.scope = EnvelopeScope::Absolute;
    track.mode = mode;
    track.startTime = startTime;
    track.endTime = endTime;
    track.strength = strength;
    return track;
}

EnvelopeTrack EnvelopeTrack::makeEntry(QString targetPropertyPath,
                                       RationalTime startTime,
                                       RationalTime endTime,
                                       EnvelopeMode mode,
                                       double strength)
{
    EnvelopeTrack track = makeAbsolute(std::move(targetPropertyPath), startTime, endTime, mode, strength);
    track.scope = EnvelopeScope::Entry;
    return track;
}

EnvelopeTrack EnvelopeTrack::makeExit(QString targetPropertyPath,
                                      RationalTime startTime,
                                      RationalTime endTime,
                                      EnvelopeMode mode,
                                      double strength)
{
    EnvelopeTrack track = makeAbsolute(std::move(targetPropertyPath), startTime, endTime, mode, strength);
    track.scope = EnvelopeScope::Exit;
    return track;
}

EnvelopePreset EnvelopePreset::make(QString name,
                                    QString targetPropertyPath,
                                    std::vector<EnvelopeTrack> tracks)
{
    EnvelopePreset preset;
    preset.name = std::move(name);
    preset.targetPropertyPath = std::move(targetPropertyPath);
    preset.tracks = std::move(tracks);
    return preset;
}

void EnvelopePreset::addTrack(const EnvelopeTrack& track)
{
    tracks.push_back(track);
}

EnvelopePreset makeBlurInEnvelopePreset(QString targetPropertyPath,
                                        RationalTime startTime,
                                        RationalTime endTime,
                                        double strength)
{
    return EnvelopePreset::make(
        QStringLiteral("Blur In"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeEntry(QString{}, startTime, endTime, EnvelopeMode::Override, strength)
        });
}

EnvelopePreset makeBlurOutEnvelopePreset(QString targetPropertyPath,
                                         RationalTime startTime,
                                         RationalTime endTime,
                                         double strength)
{
    return EnvelopePreset::make(
        QStringLiteral("Blur Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeExit(QString{}, startTime, endTime, EnvelopeMode::Override, strength)
        });
}

EnvelopePreset makeSaturationOutEnvelopePreset(QString targetPropertyPath,
                                               RationalTime startTime,
                                               RationalTime endTime,
                                               double strength)
{
    return EnvelopePreset::make(
        QStringLiteral("Fade Saturation Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeExit(QString{}, startTime, endTime, EnvelopeMode::Multiply, strength)
        });
}

EnvelopePreset makeGlowInEnvelopePreset(QString targetPropertyPath,
                                        RationalTime startTime,
                                        RationalTime endTime,
                                        double strength)
{
    return EnvelopePreset::make(
        QStringLiteral("Glow In"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeEntry(QString{}, startTime, endTime, EnvelopeMode::Add, strength)
        });
}

EnvelopePreset makeExposureOutEnvelopePreset(QString targetPropertyPath,
                                             RationalTime startTime,
                                             RationalTime endTime,
                                             double strength)
{
    return EnvelopePreset::make(
        QStringLiteral("Exposure Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeExit(QString{}, startTime, endTime, EnvelopeMode::Multiply, strength)
        });
}

EnvelopePreset makeBlurInOutEnvelopePreset(QString targetPropertyPath,
                                           RationalTime inStartTime,
                                           RationalTime inEndTime,
                                           RationalTime outStartTime,
                                           RationalTime outEndTime,
                                           double inStrength,
                                           double outStrength)
{
    return EnvelopePreset::make(
        QStringLiteral("Blur In/Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeEntry(QString{}, inStartTime, inEndTime, EnvelopeMode::Override, inStrength),
            EnvelopeTrack::makeExit(QString{}, outStartTime, outEndTime, EnvelopeMode::Override, outStrength)
        });
}

EnvelopePreset makeGlowInOutEnvelopePreset(QString targetPropertyPath,
                                           RationalTime inStartTime,
                                           RationalTime inEndTime,
                                           RationalTime outStartTime,
                                           RationalTime outEndTime,
                                           double inStrength,
                                           double outStrength)
{
    return EnvelopePreset::make(
        QStringLiteral("Glow In/Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeEntry(QString{}, inStartTime, inEndTime, EnvelopeMode::Add, inStrength),
            EnvelopeTrack::makeExit(QString{}, outStartTime, outEndTime, EnvelopeMode::Multiply, outStrength)
        });
}

EnvelopePreset makeExposureInOutEnvelopePreset(QString targetPropertyPath,
                                               RationalTime inStartTime,
                                               RationalTime inEndTime,
                                               RationalTime outStartTime,
                                               RationalTime outEndTime,
                                               double inStrength,
                                               double outStrength)
{
    return EnvelopePreset::make(
        QStringLiteral("Exposure In/Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeEntry(QString{}, inStartTime, inEndTime, EnvelopeMode::Override, inStrength),
            EnvelopeTrack::makeExit(QString{}, outStartTime, outEndTime, EnvelopeMode::Multiply, outStrength)
        });
}

EnvelopePreset makeOpacityFadeInOutEnvelopePreset(QString targetPropertyPath,
                                                  RationalTime inStartTime,
                                                  RationalTime inEndTime,
                                                  RationalTime outStartTime,
                                                  RationalTime outEndTime,
                                                  double inStrength,
                                                  double outStrength)
{
    return EnvelopePreset::make(
        QStringLiteral("Opacity Fade In/Out"),
        std::move(targetPropertyPath),
        {
            EnvelopeTrack::makeEntry(QString{}, inStartTime, inEndTime, EnvelopeMode::Multiply, inStrength),
            EnvelopeTrack::makeExit(QString{}, outStartTime, outEndTime, EnvelopeMode::Multiply, outStrength)
        });
}

} // namespace ArtifactCore
