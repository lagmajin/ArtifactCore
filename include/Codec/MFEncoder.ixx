module;
#include "../Define/DllExportMacro.hpp"
#include <QString>
#include <cstdint>
#include <memory>

export module Codec.MFEncoder;

export namespace ArtifactCore {

// Windows Media Foundation で BGRA フレームを H.264 MP4 へ書き出すエンコーダ。
// 2026-12-11 に削除した未完成スタブ（旧 `InitWriter` のみ）の後継であり、
// 旧 `using MFEncoder = MFFrameExtractor` エイリアスとは無関係の別クラス。
// COM/MF の初期化は内部の共通セッション（MFSupport）に閉じ、公開
// インターフェースには Media Foundation の型を持ち込まない。
// スレッドセーフではないため、1インスタンスは1スレッドからのみ使用すること。
class LIBRARY_DLL_API MFEncoder {
public:
  MFEncoder();
  ~MFEncoder();

  MFEncoder(const MFEncoder&) = delete;
  MFEncoder& operator=(const MFEncoder&) = delete;
  MFEncoder(MFEncoder&&) = delete;
  MFEncoder& operator=(MFEncoder&&) = delete;

  // 出力先を開く。width/height は H.264 の制約により偶数必須。
  // frameRate が 0 以下の場合は 30fps として扱う。bitRate が 0 以下の場合は既定値。
  bool open(const QString& outputPath, int width, int height, double frameRate,
            int bitRate = 4'000'000);

  // 1フレームを書き出す。bgra は strideBytes 間隔の4バイト/ピクセル行の先頭。
  // timestamp/duration は 100ns 単位で、timestamp は単調非減少でなければならない。
  bool writeFrame(const std::uint8_t* bgra, int strideBytes,
                  int64_t timestamp, int64_t duration);

  // 書き出しを完了させる（成功した場合のみMP4として閉じられる）。
  bool finalize();

  void close();
  bool isOpen() const;

  QString lastError() const;

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace ArtifactCore
