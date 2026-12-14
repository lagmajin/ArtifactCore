module;
#include <Codec/MFSupport.hpp>
#include <QString>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

module Codec.MFEncoder;

namespace ArtifactCore {
namespace {

QString hrError(const QString& operation, HRESULT hr)
{
  return QStringLiteral("%1 failed (0x%2)")
      .arg(operation)
      .arg(static_cast<quint32>(hr), 8, 16, QChar('0'));
}

}  // namespace

class MFEncoder::Impl {
public:
  MediaFoundationSupport::Session session_;
  MediaFoundationSupport::H264Writer writer_;
  bool opened_ = false;
  bool finalized_ = false;
  int width_ = 0;
  int height_ = 0;
  int64_t lastTimestamp_ = 0;
  bool hasTimestamp_ = false;
  QString lastError_;
  std::vector<std::uint8_t> scratch_;

  bool open(const QString& outputPath, int width, int height, double frameRate, int bitRate)
  {
    close();
    lastError_.clear();

    if (outputPath.isEmpty()) {
      lastError_ = QStringLiteral("Output path is empty");
      return false;
    }
    if (!session_.ok()) {
      lastError_ = hrError(QStringLiteral("MFStartup"), session_.mfStartupHr());
      return false;
    }
    if (width <= 0 || height <= 0 || (width % 2) != 0 || (height % 2) != 0) {
      lastError_ = QStringLiteral("Width and height must be positive even numbers");
      return false;
    }

    std::uint32_t fpsNumerator = 30;
    std::uint32_t fpsDenominator = 1;
    if (frameRate > 0.0 && std::isfinite(frameRate)) {
      fpsNumerator = static_cast<std::uint32_t>(std::lround(frameRate * 1000.0));
      fpsDenominator = 1000;
      if (fpsNumerator == 0) {
        fpsNumerator = 30;
        fpsDenominator = 1;
      }
    }
    const std::uint32_t bitrate = bitRate > 0
        ? static_cast<std::uint32_t>(bitRate) : 4'000'000u;

    HRESULT hr = S_OK;
    if (!writer_.Open(outputPath.toStdWString(), static_cast<std::uint32_t>(width),
                      static_cast<std::uint32_t>(height), fpsNumerator, fpsDenominator,
                      bitrate, &hr)) {
      lastError_ = hrError(QStringLiteral("Open H.264 sink writer"), hr);
      writer_.Close();
      return false;
    }

    width_ = width;
    height_ = height;
    opened_ = true;
    finalized_ = false;
    hasTimestamp_ = false;
    lastTimestamp_ = 0;
    return true;
  }

  bool writeFrame(const std::uint8_t* bgra, int strideBytes, int64_t timestamp, int64_t duration)
  {
    if (!opened_ || finalized_) {
      lastError_ = QStringLiteral("Encoder is not open");
      return false;
    }
    if (!bgra || strideBytes < width_ * 4) {
      lastError_ = QStringLiteral("Invalid frame buffer or stride");
      return false;
    }
    if (timestamp < 0 || duration < 0) {
      lastError_ = QStringLiteral("Timestamp and duration must not be negative");
      return false;
    }
    if (hasTimestamp_ && timestamp < lastTimestamp_) {
      lastError_ = QStringLiteral("Frame timestamps must be non-decreasing");
      return false;
    }

    const std::uint8_t* packed = bgra;
    const int packedStride = width_ * 4;
    if (strideBytes != packedStride) {
      scratch_.assign(static_cast<size_t>(packedStride) * static_cast<size_t>(height_), 0);
      for (int y = 0; y < height_; ++y) {
        std::memcpy(scratch_.data() + static_cast<size_t>(y) * static_cast<size_t>(packedStride),
                    bgra + static_cast<size_t>(y) * static_cast<size_t>(strideBytes),
                    static_cast<size_t>(packedStride));
      }
      packed = scratch_.data();
    }

    const HRESULT hr = writer_.WriteFrame(packed, static_cast<std::uint32_t>(width_),
                                          static_cast<std::uint32_t>(height_),
                                          timestamp, duration);
    if (FAILED(hr)) {
      lastError_ = hrError(QStringLiteral("Write H.264 frame"), hr);
      return false;
    }
    lastTimestamp_ = timestamp;
    hasTimestamp_ = true;
    return true;
  }

  bool finalize()
  {
    if (!opened_) {
      lastError_ = QStringLiteral("Encoder is not open");
      return false;
    }
    if (finalized_) {
      return true;
    }
    const HRESULT hr = writer_.Finalize();
    if (FAILED(hr)) {
      lastError_ = hrError(QStringLiteral("Finalize H.264 stream"), hr);
      return false;
    }
    finalized_ = true;
    return true;
  }

  void close()
  {
    writer_.Close();
    opened_ = false;
    finalized_ = false;
    width_ = 0;
    height_ = 0;
    hasTimestamp_ = false;
    lastTimestamp_ = 0;
    scratch_.clear();
    scratch_.shrink_to_fit();
  }

  bool isOpen() const { return opened_ && !finalized_; }
};

MFEncoder::MFEncoder() : impl_(std::make_unique<Impl>()) {}

MFEncoder::~MFEncoder() = default;

bool MFEncoder::open(const QString& outputPath, int width, int height, double frameRate, int bitRate)
{
  return impl_->open(outputPath, width, height, frameRate, bitRate);
}

bool MFEncoder::writeFrame(const std::uint8_t* bgra, int strideBytes, int64_t timestamp, int64_t duration)
{
  return impl_->writeFrame(bgra, strideBytes, timestamp, duration);
}

bool MFEncoder::finalize()
{
  return impl_->finalize();
}

void MFEncoder::close()
{
  impl_->close();
}

bool MFEncoder::isOpen() const
{
  return impl_->isOpen();
}

QString MFEncoder::lastError() const
{
  return impl_->lastError_;
}

}  // namespace ArtifactCore
