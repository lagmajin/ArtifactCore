module;
#include <utility>

#include <QString>
#include <QPointF>
#include <QRectF>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <vector>
#include <array>
#include <memory>
#include <functional>
#include <utility>
#include <thread>
#include <mutex>
#include <atomic>
#include <opencv2/core/mat.hpp>

export module Tracking.MotionTracker;

import Core.ArtifactFunctionRef;

export namespace ArtifactCore {

/// トラッキング方法
enum class TrackingMethod {
    OpticalFlow,    ///< オプティカルフロー（高精度）
    FeatureBased,   ///< 特徴点ベース（高速）
    TemplateMatch,  ///< テンプレートマッチング
    Hybrid          ///< ハイブリッド
};

/// トラッキング品質
enum class TrackingQuality {
    Fast,       ///< 高速・低精度
    Normal,     ///< 標準
    High,       ///< 高精度
    Ultra       ///< 最高精度
};

/// トラッカータイプ
enum class TrackerType {
    Point,      ///< 点トラッカー
    Planar,     ///< 平面トラッカー
    Spline,     ///< スプライントラッカー
    Perspective ///< パースペクティブトラッカー
};

/// トラッキングポイント
struct TrackPoint {
    int id;                 ///< ポイントID
    QPointF position;       ///< 現在位置
    QPointF velocity;       ///< 速度ベクトル
    double confidence;      ///< 信頼度 (0-1)
    bool active = true;     ///< アクティブかどうか
    
    TrackPoint() = default;
    TrackPoint(int id_, const QPointF& pos) : id(id_), position(pos), confidence(1.0) {}
};

/// トラッキングデータ（1フレーム分）
struct TrackFrame {
    double time = 0.0;                  ///< 時間（秒）
    std::vector<TrackPoint> points;     ///< トラッキングポイント
    std::array<double, 9> homography = {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};
    bool hasHomography = false;
    double overallConfidence = 1.0;     ///< 全体の信頼度
    
    TrackPoint* findPoint(int id);
    const TrackPoint* findPoint(int id) const;
    void sortPointsById();
    bool projectPoint(const QPointF& source, QPointF& projected) const;
    bool projectRect(const QRectF& source, std::array<QPointF, 4>& projected) const;
};

/// トラッキング結果
struct TrackResult {
    int schemaVersion = 1;              ///< 結果スキーマ版本
    int trackerId = 0;                  ///< トラッカーID
    QString name;                       ///< 名前
    QString sourceName;                 ///< 元ソース名
    QString sourcePath;                 ///< 元ソースパス
    QString sourceType;                 ///< 元ソース種別
    std::vector<TrackFrame> frames;     ///< フレームごとのデータ
    std::vector<double> failureFrames;  ///< 失敗したフレーム時刻
    double startTime = 0.0;             ///< 開始時間
    double endTime = 0.0;               ///< 終了時間
    bool isValid = false;               ///< 有効かどうか
    
    /// 指定時間の補間データを取得
    TrackFrame interpolateAt(double time) const;
    
    /// 全ポイントの平均位置を取得
    QPointF averagePosition(double time) const;
    
    /// モーションパスを取得
    std::vector<QPointF> motionPath(int pointId) const;
    /// Allocation-free variant for per-frame draw code: fills `outPath` and
    /// reports whether the point has enough samples to draw a polyline.
    bool motionPath(int pointId, std::vector<QPointF>& outPath) const;

    /// フレームを時間順・ポイントID順に整える
    void normalize();
    
    /// フレームを追加または置換する
    void setFrame(TrackFrame frame);

    /// 失敗フレームを記録する
    void addFailureFrame(double time);

    /// 失敗フレーム記録を消去する
    void clearFailureFrames();
    
    /// フレーム数取得
    size_t frameCount() const;
};

/// トラッカー設定
struct TrackerSettings {
    TrackingMethod method = TrackingMethod::OpticalFlow;
    TrackingQuality quality = TrackingQuality::Normal;
    TrackerType type = TrackerType::Point;
    
    // 検出パラメータ
    int maxFeatures = 100;          ///< 最大特徴点数
    double minDistance = 10.0;      ///< 特徴点間の最小距離
    int windowSize = 21;            ///< 追跡ウィンドウサイズ
    int maxPyramidLevel = 3;        ///< ピラミッドレベル数
    
    // 閾値
    double confidenceThreshold = 0.5;   ///< 信頼度閾値
    double errorThreshold = 10.0;       ///< エラー閾値（ピクセル）
    
    // 前後トラッキング
    bool trackForward = true;
    bool trackBackward = false;
    
    // サブピクセル精度
    bool subpixelAccuracy = true;
    int subpixelIterations = 10;
    
    // 検索領域
    QRectF searchRegion;            ///< 検索領域（空なら全体）
    
    /// デフォルト設定
    static TrackerSettings fast();
    static TrackerSettings normal();
    static TrackerSettings highQuality();
};

/// トラッキング領域
struct TrackRegion {
    int id;
    QRectF bounds;                  ///< バウンディングボックス
    std::vector<QPointF> points;    ///< 内部のトラッキングポイント
    QPointF center() const;
};

/// カメラ solve に使用する 3D/2D 対応点。
struct CameraCorrespondence {
    std::array<double, 3> worldPosition{};
    QPointF imagePosition;
    double weight = 1.0;
};

struct CameraSolveSettings {
    double focalLengthX = 1.0;
    double focalLengthY = 1.0;
    double principalPointX = 0.0;
    double principalPointY = 0.0;
    std::array<double, 8> distortion{}; ///< k1, k2, p1, p2, k3...k6.
    double reprojectionError = 3.0;
    double confidence = 0.995;
    int iterations = 200;
    bool useExtrinsicGuess = false;
};

struct CameraPose {
    std::array<double, 3> rotation{};     ///< Rodrigues rotation vector.
    std::array<double, 3> translation{};  ///< World-to-camera translation.
};

struct CameraSolveResult {
    bool valid = false;
    CameraPose pose;
    double meanReprojectionError = 0.0;
    double maxReprojectionError = 0.0;
    std::vector<int> inlierIndices;
    QString diagnostic;
};

struct CameraPoseFrame {
    double time = 0.0;
    CameraPose pose;
    double meanReprojectionError = 0.0;
    double maxReprojectionError = 0.0;
    bool valid = false;
    QString diagnostic;
};

struct CameraPoseStream {
    int schemaVersion = 1;
    CameraSolveSettings solveSettings;
    bool cancelled = false;
    std::vector<CameraPoseFrame> frames;
    int validFrameCount() const;
    int failedFrameCount() const;
    double averageReprojectionError() const;
    /// Interpolate between neighboring valid poses; returns false when no valid pose exists.
    bool interpolatePoseAt(double time, CameraPoseFrame& out) const;
    void normalize();
};

/// Solve a calibrated camera pose from world/image correspondences.
/// The function is side-effect free with respect to project/layer state.
CameraSolveResult solveCameraPose(
    const std::vector<CameraCorrespondence>& correspondences,
    const CameraSolveSettings& settings = CameraSolveSettings());

CameraPoseStream solveCameraPoseStream(
    const std::vector<std::pair<double, std::vector<CameraCorrespondence>>>& samples,
    const CameraSolveSettings& settings = CameraSolveSettings());

QString cameraPoseStreamToJson(const CameraPoseStream& stream);
bool cameraPoseStreamFromJson(const QString& json, CameraPoseStream& stream);

class CameraSolveJob {
public:
    using Samples = std::vector<std::pair<double, std::vector<CameraCorrespondence>>>;
    using ProgressCallback = std::function<void(double)>;

    CameraSolveJob() = default;
    ~CameraSolveJob();
    CameraSolveJob(const CameraSolveJob&) = delete;
    CameraSolveJob& operator=(const CameraSolveJob&) = delete;

    bool start(Samples samples, CameraSolveSettings settings,
               ProgressCallback progress = nullptr);
    void cancel();
    void wait();
    bool isRunning() const;
    CameraPoseStream result() const;

private:
    mutable std::mutex mutex_;
    std::thread worker_;
    std::atomic_bool cancelRequested_{false};
    bool running_ = false;
    CameraPoseStream result_;
};

/// モーショントラッカー
class MotionTracker {
public:
    MotionTracker();
    // 保存済みトラッカーを復元するには、保存済みの ID を指定して生成する。
    // 復元時は自動採番にせず、プロジェクト文書が保持している
    // ArtifactVideoLayer::motionTrackerId との対応をそのまま保つ。
    explicit MotionTracker(int persistedId);
    ~MotionTracker();
    
    MotionTracker(const MotionTracker& other);
    MotionTracker& operator=(const MotionTracker& other);
    MotionTracker(MotionTracker&& other) noexcept;
    MotionTracker& operator=(MotionTracker&& other) noexcept;
    
    // 設定
    void setSettings(const TrackerSettings& settings);
    TrackerSettings settings() const;
    void setTrackerType(TrackerType type);
    TrackerType trackerType() const;
    void setName(const QString& name);
    QString name() const;
    int id() const;
    
    // トラッキング領域設定
    int addTrackPoint(const QPointF& point);
    void addTrackPoints(const std::vector<QPointF>& points);
    int addTrackRegion(const QRectF& bounds);
    void removeTrackPoint(int pointId);
    void removeTrackRegion(int regionId);
    void clearTrackPoints();
    void clearTrackRegions();
    int trackPointCount() const;
    int trackRegionCount() const;
    TrackPoint trackPoint(int index) const;
    std::vector<TrackPoint> trackPoints() const;
    /// 最初のトラッキング点の実ID。復元済み結果も参照し、未登録時は -1。
    int firstTrackPointId() const;
    
    // トラッキング実行
    void setFrame(double time, const QImage& frame);
    void setFrame(double time, const cv::Mat& frame);
    void setSearchRegion(const QRectF& region);
    QRectF searchRegion() const;
    bool trackForward(double fromTime, double toTime);
    bool trackBackward(double fromTime, double toTime);
    bool trackRange(double startTime, double endTime, 
                    ArtifactFunctionRef<bool(double progress)> progressCallback = nullptr);
    bool trackBackwardRange(
        double startTime, double endTime,
        ArtifactFunctionRef<bool(double progress)> progressCallback = nullptr);
    bool trackAll(ArtifactFunctionRef<bool(double progress)> progressCallback = nullptr);
    void stopTracking();
    bool isTracking() const;
    void resetTracking();
    void clearTrackingData();
    
    // 結果取得
    TrackResult result() const;
    /// Same data as result() without copying. Viewport draw code runs every
    /// frame, so copying the whole frame/point vector there was an avoidable
    /// per-frame allocation.
    const TrackResult& resultRef() const;
    /// Frame nearest to `time`, or nullptr when the result is empty.
    const TrackFrame* frameAt(double time) const;
    /// Motion path built into a caller-provided buffer to keep draw code
    /// allocation-free. Returns false when the point has fewer than two samples.
    bool motionPath(int pointId, std::vector<QPointF>& outPath) const;
    QPointF pointPositionAt(int pointId, double time) const;
    std::vector<QPointF> allPointPositionsAt(double time) const;
    bool projectRegionAt(double time, const QRectF& source,
                         std::array<QPointF, 4>& projected) const;
    /// 指定領域を全トラッキング結果へ投影した四隅キーフレームを返す。
    /// 不正な時刻・座標・射影結果は出力から除外する。
    std::vector<std::pair<double, std::array<QPointF, 4>>>
    exportProjectedRegionKeyframes(const QRectF& source) const;
    QPointF displacementAt(double time) const;
    double rotationAt(double time) const;
    QPointF scaleAt(double time) const;
    std::vector<QPointF> motionPath(int pointId) const;
    std::vector<std::pair<double, QPointF>> exportKeyframes(int pointId) const;
    bool hasResult() const;
    
    // 統計・解析
    double averageConfidence() const;
    double qualityScore() const;
    std::vector<double> problemFrames() const;
    QPointF averageVelocity() const;
    double totalDistance(int pointId) const;
    
    // 補正
    void filterByConfidence(double threshold);
    void smoothTrack(int windowSize = 5);
    void removeOutliers(double threshold = 3.0);
    void applyCorrection(double time, int pointId, const QPointF& correctedPosition);
    
    // ユーティリティ
    static std::array<double, 9> computeHomography(
        const std::vector<QPointF>& srcPoints,
        const std::vector<QPointF>& dstPoints);

    // シリアライズ
    bool saveToFile(const QString& filePath) const;
    bool loadFromFile(const QString& filePath);
    QString toJson() const;
    bool fromJson(const QString& json);

private:
    class Impl;
    Impl* impl_;
};

/// トラッカーマネージャー
class TrackerManager {
public:
    static TrackerManager& instance();
    MotionTracker* createTracker(const QString& name = "");
    // 保存済み ID のトラッカーを登録する。プロジェクトロード専用。
    // 既に同じ ID が登録済みの場合は nullptr を返し、復元を中断できる。
    MotionTracker* adoptTracker(std::unique_ptr<MotionTracker> tracker);
    MotionTracker* tracker(int id);
    const MotionTracker* tracker(int id) const;
    void removeTracker(int id);
    void clearTrackers();
    std::vector<MotionTracker*> allTrackers();
    // プロジェクト保存/ロード。trackers セクションへ MotionTracker::toJson()
    // の配列を書き出す。ロードは既存登録をすべて置き換える。
    QJsonArray toJson() const;
    // 復元は保存済み ID をそのまま採用する。
    void fromJson(const QJsonArray& trackers);
    int trackerCount() const;
    void trackAllTrackers(double startTime, double endTime,
                          ArtifactFunctionRef<bool(double progress)> progressCallback = nullptr);
private:
    TrackerManager();
    ~TrackerManager();
    class Impl;
    Impl* impl_;
};

namespace OpticalFlow {
    std::vector<std::pair<QPointF, QPointF>> computeFlow(
        const QImage& frame1, 
        const QImage& frame2,
        const TrackerSettings& settings = TrackerSettings::normal()
    );
    QImage computeDenseFlow(const QImage& frame1, const QImage& frame2);
    QImage visualizeFlow(const std::vector<std::pair<QPointF, QPointF>>& flow, 
                         const QSize& imageSize);
}

} // namespace ArtifactCore
