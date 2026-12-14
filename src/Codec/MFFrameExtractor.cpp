module;
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <Codec/MFSupport.hpp>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wrl/client.h>
#include "../Define/DllExportMacro.hpp"
#include <QString>
#include <algorithm>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

module Codec.MFFrameExtractor;

import Core.Parallel;
import Memory.TrackedPtr;





using Microsoft::WRL::ComPtr;

namespace ArtifactCore {

 class MFFrameExtractor::Impl {
 public:
   MediaFoundationSupport::Session session_;
   MediaFoundationSupport::VideoReader reader_;
  
  // メタデータ
  int64_t duration_ = 0;
  int width_ = 0;
  int height_ = 0;
  double frameRate_ = 0.0;
  QString codecName_;
   int rotationDegrees_ = 0;
   int stride_ = 0;
   int64_t lastExtractedTimestamp_ = 0;
   bool hasLastExtracted_ = false;
  
  // 出力設定
  OutputFormat outputFormat_ = OutputFormat::RGBA;
  int outputWidth_ = 0;
  int outputHeight_ = 0;
  Quality quality_ = Quality::Normal;
  bool hardwareAcceleration_ = true;
  
  // エラー情報
  QString lastError_;
  
  // 統計
  Statistics stats_;
  
   Impl() = default;

   ~Impl() {
    close();
   }

   bool open(const std::wstring& videoPath) {
    close();
    lastError_.clear();

    if (!session_.ok()) {
     lastError_ = QString("MFStartup failed: 0x%1").arg(static_cast<quint32>(session_.mfStartupHr()), 8, 16, QChar('0'));
     return false;
    }

    if (openReader(videoPath, hardwareAcceleration_)) {
     return true;
    }
    if (hardwareAcceleration_) {
     // Hardware transforms can reject the RGB32 output type on some
     // driver/codec combinations. Retry once with software decoding;
     // the reported error then covers both attempts.
     const QString hardwareError = lastError_;
     close();
     if (openReader(videoPath, false)) {
      return true;
     }
     lastError_ = QStringLiteral("Hardware and software Media Foundation decode both failed (hardware: %1; software: %2)")
         .arg(hardwareError, lastError_);
    }
    close();
    return false;
   }

   bool openReader(const std::wstring& videoPath, bool useHardware) {
    if (!reader_.Open(videoPath, useHardware, &lastError_)) {
     close();
     return false;
    }
    width_ = reader_.Width();
    height_ = reader_.Height();
    frameRate_ = reader_.FrameRate();
    duration_ = reader_.Duration();
    codecName_ = reader_.CodecName();
    rotationDegrees_ = reader_.RotationDegrees();
    stride_ = reader_.Stride();
    return true;
   }

  void close() {
   reader_.Close();
   duration_ = 0;
   width_ = 0;
   height_ = 0;
   frameRate_ = 0.0;
   codecName_.clear();
   rotationDegrees_ = 0;
   stride_ = 0;
   hasLastExtracted_ = false;
  }
  
   // 4バイト/ピクセルのフレームを時計回りに回転する。width/height は表示向きに更新される。
   static void RotateFrameClockwise(std::vector<uint8_t>& data, int& width, int& height, int degrees) {
    if (degrees == 0 || data.empty() || width <= 0 || height <= 0) {
     return;
    }
    const int sourceWidth = width;
    const int sourceHeight = height;
    const bool swapDimensions = degrees == 90 || degrees == 270;
    const int destinationWidth = swapDimensions ? sourceHeight : sourceWidth;
    const int destinationHeight = swapDimensions ? sourceWidth : sourceHeight;
    std::vector<uint8_t> rotated(data.size());
    for (int y = 0; y < sourceHeight; ++y) {
     for (int x = 0; x < sourceWidth; ++x) {
      int destinationX = x;
      int destinationY = y;
      switch (degrees) {
       case 90: destinationX = sourceHeight - 1 - y; destinationY = x; break;
       case 180: destinationX = sourceWidth - 1 - x; destinationY = sourceHeight - 1 - y; break;
       case 270: destinationX = y; destinationY = sourceWidth - 1 - x; break;
       default: return;
      }
      const size_t sourceIndex = (static_cast<size_t>(y) * sourceWidth + x) * 4;
      const size_t destinationIndex = (static_cast<size_t>(destinationY) * destinationWidth + destinationX) * 4;
      std::memcpy(&rotated[destinationIndex], &data[sourceIndex], 4);
     }
    }
    data = std::move(rotated);
    width = destinationWidth;
    height = destinationHeight;
   }
  std::unique_ptr<ExtractedFrame> extractFrame(int64_t timestamp) {
   if (!reader_.IsOpen()) {
    lastError_ = "Video not opened";
    return nullptr;
   }
   if (timestamp < 0) {
    lastError_ = "Negative timestamp";
    return nullptr;
   }
   
   const ULONGLONG startTimeMs = GetTickCount64();
   
   const LONGLONG frameInterval = frameRate_ > 0.0
       ? static_cast<LONGLONG>(10000000.0 / frameRate_) : 0;
   const LONGLONG tolerance = frameInterval > 0 ? frameInterval : 1;

   // 前フレームの直後を要求されている場合は seek せず逐次読みを継続する。
   bool sequential = false;
   if (hasLastExtracted_ && frameInterval > 0) {
    int64_t difference = timestamp - (lastExtractedTimestamp_ + frameInterval);
    if (difference < 0) {
     difference = -difference;
    }
    sequential = difference <= tolerance;
   }

   HRESULT hr = S_OK;
   if (!sequential) {
    // シーク
    PROPVARIANT var;
    PropVariantInit(&var);
    var.vt = VT_I8;
    var.hVal.QuadPart = timestamp;
    hr = reader_.sourceReader()->SetCurrentPosition(GUID_NULL, var);
    PropVariantClear(&var);
    if (FAILED(hr)) {
     lastError_ = QString("Seek failed: 0x%1").arg(hr, 0, 16);
     return nullptr;
    }
   }
   ComPtr<IMFSample> sample;
   ComPtr<IMFSample> fallbackSample;
   LONGLONG sampleTimestamp = 0;
   LONGLONG fallbackTimestamp = 0;
   bool haveFallback = false;
   bool endOfStream = false;
   constexpr int kMaxReadAttempts = 300;
   for (int attempt = 0; attempt < kMaxReadAttempts && !sample; ++attempt) {
    ComPtr<IMFSample> current;
    LONGLONG currentTimestamp = 0;
    DWORD streamFlags = 0;
    hr = reader_.ReadNext(&current, &streamFlags, &currentTimestamp);

    if (FAILED(hr)) {
     lastError_ = QString("ReadSample failed: 0x%1").arg(hr, 0, 16);
     return nullptr;
    }

    if (streamFlags & MF_SOURCE_READERF_ENDOFSTREAM) {
     endOfStream = true;
     break;
    }

    if (!current) {
     ::Sleep(1);
     continue;
    }

    if (currentTimestamp < timestamp - tolerance) {
     fallbackSample = current;
     fallbackTimestamp = currentTimestamp;
     haveFallback = true;
     continue;
    }

    if (currentTimestamp > timestamp && haveFallback) {
     sample = fallbackSample;
     sampleTimestamp = fallbackTimestamp;
    } else {
     sample = current;
     sampleTimestamp = currentTimestamp;
    }
   }

   if (!sample && haveFallback) {
    sample = fallbackSample;
    sampleTimestamp = fallbackTimestamp;
   }

   if (!sample) {
    lastError_ = endOfStream ? QStringLiteral("End of stream")
                             : QStringLiteral("No sample returned after seek");
    return nullptr;
   }
   // バッファ取得
   ComPtr<IMFMediaBuffer> buffer;
   hr = sample->ConvertToContiguousBuffer(&buffer);
   if (FAILED(hr)) {
    lastError_ = QString("ConvertToContiguousBuffer failed: 0x%1").arg(hr, 0, 16);
    return nullptr;
   }
   
   // バッファをロック
   BYTE* data = nullptr;
   DWORD maxLength = 0, currentLength = 0;
   hr = buffer->Lock(&data, &maxLength, &currentLength);
   if (FAILED(hr)) {
    lastError_ = QString("Buffer Lock failed: 0x%1").arg(hr, 0, 16);
    return nullptr;
   }
   struct BufferUnlockGuard {
    IMFMediaBuffer* buffer = nullptr;
    ~BufferUnlockGuard() {
     if (buffer) {
      buffer->Unlock();
     }
    }
   } unlockGuard{buffer.Get()};
   
   // ExtractedFrame を作成
   auto frame = std::make_unique<ExtractedFrame>();
   
   int outputWidth = (outputWidth_ > 0) ? outputWidth_ : width_;
   int outputHeight = (outputHeight_ > 0) ? outputHeight_ : height_;
   int stride = outputWidth * 4;  // RGBA
   
   frame->width = outputWidth;
   frame->height = outputHeight;
   frame->stride = stride;
   frame->timestamp = sampleTimestamp;
   lastExtractedTimestamp_ = sampleTimestamp;
   hasLastExtracted_ = true;
   frame->frameNumber = frameRate_ > 0.0
       ? static_cast<int>(sampleTimestamp * frameRate_ / 10000000)
       : 0;
   frame->data.resize(stride * outputHeight);
   
   // データをコピー（RGB32 → RGBA）。デコード行にはパディングがありうる。
   const int sourceStride = stride_ > 0 ? stride_ : width_ * 4;
   const size_t sourceBytesNeeded = static_cast<size_t>(std::max(0, sourceStride)) *
       static_cast<size_t>(std::max(0, height_));
   if (outputWidth == width_ && outputHeight == height_) {
    if (!data || currentLength < sourceBytesNeeded) {
     frame->data.clear();
     lastError_ = "Invalid decoded frame dimensions";
     return nullptr;
    }
    if (sourceStride == width_ * 4) {
     std::memcpy(frame->data.data(), data, frame->data.size());
    } else {
     // サイズ分コピー（行パディングを除去）
     for (int y = 0; y < height_; ++y) {
      std::memcpy(frame->data.data() + static_cast<size_t>(y) * static_cast<size_t>(stride),
                  data + static_cast<size_t>(y) * static_cast<size_t>(sourceStride),
                  static_cast<size_t>(width_) * 4u);
     }
    }
   } else {
    // Resample with nearest-neighbour here so the requested output
    // dimensions do not produce a cropped or partially initialized frame.
    const size_t sourceRowBytes = static_cast<size_t>(std::max(0, sourceStride));
    const size_t sourceBytes = sourceRowBytes * static_cast<size_t>(std::max(0, height_));
    if (data && sourceRowBytes > 0 && sourceBytes <= currentLength) {
      Parallel::For(0, outputHeight, outputWidth * outputHeight, [&](int y) {
       MediaFoundationSupport::ResizeNearestBGRARow(
           data, width_, height_, sourceStride,
           frame->data.data() + static_cast<size_t>(y) * static_cast<size_t>(stride),
           outputWidth, y, outputHeight, stride);
      });
    } else {
      frame->data.clear();
      lastError_ = "Invalid decoded frame dimensions";
      return nullptr;
    }
   }
   
   // メタデータの回転を適用する（ピクセル自体を表示向きにする）
   if (rotationDegrees_ != 0) {
    RotateFrameClockwise(frame->data, frame->width, frame->height, rotationDegrees_);
   }
   frame->rotationDegrees = rotationDegrees_;

   // フォーマット変換
   if (outputFormat_ != OutputFormat::RGBA) {
    convertFormat(frame->data, frame->width, frame->height, outputFormat_);
   }
   frame->stride = frame->width *
       ((outputFormat_ == OutputFormat::RGB || outputFormat_ == OutputFormat::BGR) ? 3 : 4);
   
   // 統計を更新
   const ULONGLONG durationMs = GetTickCount64() - startTimeMs;
   
   stats_.totalFramesExtracted++;
   stats_.totalBytesProcessed += frame->data.size();
   stats_.averageExtractionTimeMs = 
    (stats_.averageExtractionTimeMs * (stats_.totalFramesExtracted - 1) + durationMs) 
    / stats_.totalFramesExtracted;
   
   return frame;
  }
  
  void convertFormat(std::vector<uint8_t>& data, int width, int height, OutputFormat format) {
   // RGBA 以外のフォーマットへの変換
   // 指定された format に変換する
   // 未対応の場合は変換せずそのまま返す
   
   switch (format) {
   case OutputFormat::BGR:
    // RGBA から BGR へ：アルファを除去し R/B を入れ替え
    {
     std::vector<uint8_t> temp(static_cast<size_t>(width) * height * 3);
     Parallel::For(0, width * height, width * height, [&](int pixel) {
      const size_t source = static_cast<size_t>(pixel) * 4;
      const size_t destination = static_cast<size_t>(pixel) * 3;
      temp[destination + 0] = data[source + 2];  // B
      temp[destination + 1] = data[source + 1];  // G
      temp[destination + 2] = data[source + 0];  // R
     });
     data = std::move(temp);
    }
    break;
    
   case OutputFormat::RGB:
    // RGBA から RGB へ：アルファを除去
    {
     std::vector<uint8_t> temp(static_cast<size_t>(width) * height * 3);
     Parallel::For(0, width * height, width * height, [&](int pixel) {
      const size_t source = static_cast<size_t>(pixel) * 4;
      const size_t destination = static_cast<size_t>(pixel) * 3;
      temp[destination + 0] = data[source + 0];  // R
      temp[destination + 1] = data[source + 1];  // G
      temp[destination + 2] = data[source + 2];  // B
     });
     data = std::move(temp);
    }
    break;
    
   case OutputFormat::BGRA:
    // RGBA から BGRA へ：R/B を入れ替え
    Parallel::For(0, width * height, width * height, [&](int pixel) {
     const size_t i = static_cast<size_t>(pixel) * 4;
     std::swap(data[i], data[i + 2]);
    });
    break;
    
   default:
    break;
   }
  }
 };

 // MFFrameExtractor 
 
MFFrameExtractor::MFFrameExtractor() : impl_(std::make_unique<Impl>()) {}

 MFFrameExtractor::~MFFrameExtractor() = default;

 bool MFFrameExtractor::open(const QString& videoPath) {
  return open(videoPath.toStdWString());
 }

 bool MFFrameExtractor::open(const std::wstring& videoPath) {
  return impl_->open(videoPath);
 }

 void MFFrameExtractor::close() {
  impl_->close();
 }

 bool MFFrameExtractor::isOpen() const {
  return impl_->reader_.IsOpen();
 }

 int64_t MFFrameExtractor::getDuration() const {
  return impl_->duration_;
 }

 double MFFrameExtractor::getDurationSeconds() const {
  return impl_->duration_ / 10000000.0;
 }

 int MFFrameExtractor::getWidth() const {
  return (impl_->rotationDegrees_ == 90 || impl_->rotationDegrees_ == 270) ? impl_->height_ : impl_->width_;
 }

 int MFFrameExtractor::getHeight() const {
  return (impl_->rotationDegrees_ == 90 || impl_->rotationDegrees_ == 270) ? impl_->width_ : impl_->height_;
 }

 double MFFrameExtractor::getFrameRate() const {
  return impl_->frameRate_;
 }

 int64_t MFFrameExtractor::getTotalFrames() const {
  if (impl_->frameRate_ <= 0.0) return 0;
  return static_cast<int64_t>(getDurationSeconds() * impl_->frameRate_);
 }

 QString MFFrameExtractor::getCodecName() const {
  return impl_->codecName_;
 }

 int MFFrameExtractor::getRotationDegrees() const {
  return impl_->rotationDegrees_;
 }

 std::unique_ptr<ExtractedFrame> MFFrameExtractor::extractFrameAtTime(int64_t timestamp) {
  return impl_->extractFrame(timestamp);
 }

 std::unique_ptr<ExtractedFrame> MFFrameExtractor::extractFrameAtIndex(int64_t frameIndex) {
  if (frameIndex < 0) {
   impl_->lastError_ = "Negative frame index";
   return nullptr;
  }
  if (impl_->frameRate_ <= 0.0) {
   impl_->lastError_ = "Frame rate is not available";
   return nullptr;
  }
  int64_t timestamp = static_cast<int64_t>(frameIndex * 10000000.0 / impl_->frameRate_);
  return extractFrameAtTime(timestamp);
 }

 std::unique_ptr<ExtractedFrame> MFFrameExtractor::extractFrameAtSeconds(double seconds) {
  int64_t timestamp = static_cast<int64_t>(seconds * 10000000.0);
  return extractFrameAtTime(timestamp);
 }

 std::vector<std::unique_ptr<ExtractedFrame>> MFFrameExtractor::extractFrames(
  const std::vector<int64_t>& frameIndices) {
  std::vector<std::unique_ptr<ExtractedFrame>> frames;
  frames.reserve(frameIndices.size());
  
  for (int64_t index : frameIndices) {
   auto frame = extractFrameAtIndex(index);
   if (frame) {
    frames.push_back(std::move(frame));
   }
  }
  
  return frames;
 }

 std::vector<std::unique_ptr<ExtractedFrame>> MFFrameExtractor::extractUniformFrames(int count) {
  int64_t totalFrames = getTotalFrames();
  if (totalFrames <= 0 || count <= 0) return {};
  
  std::vector<int64_t> indices;
  indices.reserve(count);
  
  for (int i = 0; i < count; ++i) {
   int64_t frameIndex = (totalFrames * i) / count;
   indices.push_back(frameIndex);
  }
  
  return extractFrames(indices);
 }

 std::vector<std::unique_ptr<ExtractedFrame>> MFFrameExtractor::extractFrameRange(
  int64_t startFrame, int64_t endFrame, int step) {
  std::vector<int64_t> indices;
  if (step <= 0) step = 1;
  for (int64_t i = startFrame; i <= endFrame; i += step) {
   indices.push_back(i);
  }
  return extractFrames(indices);
 }

 void MFFrameExtractor::setOutputFormat(OutputFormat format) {
  impl_->outputFormat_ = format;
 }

 MFFrameExtractor::OutputFormat MFFrameExtractor::getOutputFormat() const {
  return impl_->outputFormat_;
 }

 void MFFrameExtractor::setOutputSize(int width, int height) {
  impl_->outputWidth_ = width;
  impl_->outputHeight_ = height;
 }

 void MFFrameExtractor::clearOutputSize() {
  impl_->outputWidth_ = 0;
  impl_->outputHeight_ = 0;
 }

 bool MFFrameExtractor::hasCustomOutputSize() const {
  return impl_->outputWidth_ > 0 && impl_->outputHeight_ > 0;
 }

 void MFFrameExtractor::setQuality(Quality quality) {
  impl_->quality_ = quality;
 }

 MFFrameExtractor::Quality MFFrameExtractor::getQuality() const {
  return impl_->quality_;
 }

 void MFFrameExtractor::setHardwareAcceleration(bool enable) {
  impl_->hardwareAcceleration_ = enable;
 }

 bool MFFrameExtractor::isHardwareAccelerationEnabled() const {
  return impl_->hardwareAcceleration_;
 }

 QString MFFrameExtractor::lastError() const {
  return impl_->lastError_;
 }

 bool MFFrameExtractor::hasError() const {
  return !impl_->lastError_.isEmpty();
 }

 void MFFrameExtractor::clearError() {
  impl_->lastError_.clear();
 }

 MFFrameExtractor::Statistics MFFrameExtractor::getStatistics() const {
  return impl_->stats_;
 }

 void MFFrameExtractor::resetStatistics() {
  impl_->stats_ = Statistics{};
 }

}
