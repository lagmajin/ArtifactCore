module;
#include "../Define/DllExportMacro.hpp"
#include <QString>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

export module Codec.MFFrameExtractor;

export namespace ArtifactCore {

// 抽出フレーム（RGBA/RGB/BGR/BGRA のいずれか、stride は行バイト数）
struct ExtractedFrame {
  std::vector<uint8_t> data;
  int width = 0;
  int height = 0;
  int stride = 0;
  int64_t timestamp = 0;  // 100ns 単位
  int frameNumber = 0;
  int rotationDegrees = 0;  // 適用済みの回転角度（0/90/180/270）。width/height は表示向きの寸法

  bool isValid() const { return !data.empty() && width > 0 && height > 0; }

  size_t dataSize() const { return data.size(); }
};

// Windows Media Foundation で動画を開き、フレームを時刻/番号から抽出する。
// COM/MF の初期化・解放は Impl 側に閉じ、公開インターフェースには
// Media Foundation の型を持ち込まない。スレッドセーフではないため、
// 1インスタンスは1スレッドからのみ使用すること。
class LIBRARY_DLL_API MFFrameExtractor {
public:
  MFFrameExtractor();
  ~MFFrameExtractor();

  // COM アフィニティを持つためコピー/ムーブ禁止
  MFFrameExtractor(const MFFrameExtractor&) = delete;
  MFFrameExtractor& operator=(const MFFrameExtractor&) = delete;
  MFFrameExtractor(MFFrameExtractor&&) = delete;
  MFFrameExtractor& operator=(MFFrameExtractor&&) = delete;

  // ファイルを開く（COM/MF初期化もコンストラクタで実施済みであること）
  bool open(const QString& videoPath);
  bool open(const std::wstring& videoPath);

  void close();

  // メタデータ取得
  bool isOpen() const;
  int64_t getDuration() const;  // 100ns 単位
  double getDurationSeconds() const;
  int getWidth() const;
  int getHeight() const;
  double getFrameRate() const;
  int64_t getTotalFrames() const;
  QString getCodecName() const;
  int getRotationDegrees() const;  // 表示のために適用される回転角度（0/90/180/270）

  // フレーム抽出（時刻は 100ns 単位）
  std::unique_ptr<ExtractedFrame> extractFrameAtTime(int64_t timestamp);

  // フレーム番号から抽出
  std::unique_ptr<ExtractedFrame> extractFrameAtIndex(int64_t frameIndex);

  // 秒から抽出
  std::unique_ptr<ExtractedFrame> extractFrameAtSeconds(double seconds);

  // 複数フレーム抽出（失敗したものは結果に含まれない）
  std::vector<std::unique_ptr<ExtractedFrame>> extractFrames(
   const std::vector<int64_t>& frameIndices);

  // 全体から等間隔にサンプリング抽出
  std::vector<std::unique_ptr<ExtractedFrame>> extractUniformFrames(int count);

  // 範囲抽出（step は 1 以上。0以下は1に丸められる）
  std::vector<std::unique_ptr<ExtractedFrame>> extractFrameRange(
   int64_t startFrame, int64_t endFrame, int step = 1);

  // 出力フォーマット設定
  enum class OutputFormat {
   RGBA,  // 32bit RGBA
   RGB,   // 24bit RGB
   BGR,   // 24bit BGR (OpenCV向け)
   BGRA   // 32bit BGRA
  };

  void setOutputFormat(OutputFormat format);
  OutputFormat getOutputFormat() const;

  // 出力サイズ設定（未設定時はソースサイズ）
  void setOutputSize(int width, int height);
  void clearOutputSize();  // サイズ指定を解除
  bool hasCustomOutputSize() const;

  // 画質設定（現在は保持のみでデコード経路には影響しない）
  enum class Quality {
   Draft,   // 低品質
   Normal,  // 標準
   High     // 高品質
  };

  void setQuality(Quality quality);
  Quality getQuality() const;

  // ハードウェアアクセラレーション設定
  void setHardwareAcceleration(bool enable);
  bool isHardwareAccelerationEnabled() const;

  // エラー情報
  QString lastError() const;
  bool hasError() const;
  void clearError();

  // 統計
  struct Statistics {
   int64_t totalFramesExtracted = 0;
   int64_t totalBytesProcessed = 0;
   double averageExtractionTimeMs = 0.0;
  };

  Statistics getStatistics() const;
  void resetStatistics();

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace ArtifactCore
