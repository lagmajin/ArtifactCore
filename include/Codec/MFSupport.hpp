#pragma once

// Shared Windows Media Foundation helpers used by both ArtifactCore
// (MFFrameExtractor) and the standalone ArtifactProxyWorker. This is a
// plain header (not a C++ module interface) so the non-module worker TU
// can include it. Implementations live in MFSupport.cpp, built as the
// ArtifactMediaFoundation static library and linked by both consumers.


#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <QString>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ArtifactCore::MediaFoundationSupport {

// Map compressed video subtypes to FFmpeg-style codec names. Uncompressed
// subtypes (RGB/NV12/...) intentionally yield an empty name.
QString CodecNameForSubtype(const GUID& subtype);

// RAII owner for CoInitializeEx + MFStartup on the current thread.
// RPC_E_CHANGED_MODE means COM was already initialized by the caller;
// that initialization is not ours to undo, so nothing is uninitialized.
class Session {
public:
    Session();

    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool ok() const { return mfInitialized_; }
    bool comInitialized() const { return comInitialized_; }
    HRESULT coInitializeHr() const { return coInitializeHr_; }
    HRESULT mfStartupHr() const { return mfStartupHr_; }

private:
    bool comInitialized_ = false;
    bool mfInitialized_ = false;
    HRESULT coInitializeHr_ = S_OK;
    HRESULT mfStartupHr_ = E_FAIL;
};

// Nearest-neighbour resize of a single destination row. Source and
// destination pixels are 4-byte BGRA/RGBA. Callers parallelize over rows.
void ResizeNearestBGRARow(const std::uint8_t* source, int sourceWidth, int sourceHeight,
                                 int sourceStride, std::uint8_t* destinationRow, int destinationWidth,
                                 int destinationY, int destinationHeight, int destinationStride);

void ResizeNearestBGRA(const std::uint8_t* source, int sourceWidth, int sourceHeight, int sourceStride,
                              std::uint8_t* destination, int destinationWidth, int destinationHeight,
                              int destinationStride);

// MF_MT_VIDEO_ROTATION values are already degrees (0/90/180/270);
// normalize defensively and snap to the nearest right angle.
inline int NormalizeRotationDegrees(int degrees)
{
    int normalized = degrees % 360;
    if (normalized < 0) {
        normalized += 360;
    }
    if (normalized < 45 || normalized >= 315) return 0;
    if (normalized < 135) return 90;
    if (normalized < 225) return 180;
    return 270;
}

// Opens a video file through IMFSourceReader and converts output to
// RGB32. Metadata (size/frame rate/duration/codec name) is captured
// from the stream; the codec name comes from the native subtype before
// conversion. Seek/positioning stays with the caller via sourceReader().
class VideoReader {
public:
    VideoReader() = default;
    VideoReader(const VideoReader&) = delete;
    VideoReader& operator=(const VideoReader&) = delete;

    ~VideoReader() { Close(); }

    bool Open(const std::wstring& path, bool hardware, QString* error);

    void Close();

    bool IsOpen() const { return reader_ != nullptr; }
    IMFSourceReader* sourceReader() const { return reader_.Get(); }

    int Width() const { return width_; }
    int Height() const { return height_; }
    double FrameRate() const { return frameRate_; }
    std::uint32_t FrameRateNumerator() const { return frameRateNumerator_; }
    std::uint32_t FrameRateDenominator() const { return frameRateDenominator_; }
    int64_t Duration() const { return duration_; }  // 100ns units
    const QString& CodecName() const { return codecName_; }
    int RotationDegrees() const { return rotationDegrees_; }
    int Stride() const { return stride_; }  // bytes per decoded row (may include padding)

    HRESULT ReadNext(Microsoft::WRL::ComPtr<IMFSample>* sample, DWORD* flags, LONGLONG* timestamp) const;

    // Enables compressed-audio passthrough for the first audio stream when
    // an AAC native type is available. Must be called before the first
    // ReadNext/ReadNextAudio. Returns false (no audio) when the stream is
    // absent or not AAC; callers should treat that as video-only, not an error.
    bool EnableAudioPassthrough();

    bool HasAudioPassthrough() const { return audioType_ != nullptr; }
    IMFMediaType* AudioInputType() const { return audioType_.Get(); }

    HRESULT ReadNextAudio(Microsoft::WRL::ComPtr<IMFSample>* sample, DWORD* flags, LONGLONG* timestamp) const;

private:
    bool ReadVideoInfo(QString* error);

    Microsoft::WRL::ComPtr<IMFSourceReader> reader_;
    Microsoft::WRL::ComPtr<IMFMediaType> audioType_;
    int width_ = 0;
    int height_ = 0;
    std::uint32_t frameRateNumerator_ = 30;
    std::uint32_t frameRateDenominator_ = 1;
    double frameRate_ = 0.0;
    int64_t duration_ = 0;
    QString codecName_;
    int rotationDegrees_ = 0;
    int stride_ = 0;
};

// H.264 MP4 writer on top of IMFSinkWriter. The input media type is the
// caller's current (RGB32) type; its frame size and frame rate are set
// to the output values here, matching the previous proxy worker logic.
class H264Writer {
public:
    H264Writer() = default;
    H264Writer(const H264Writer&) = delete;
    H264Writer& operator=(const H264Writer&) = delete;

    ~H264Writer() { Close(); }

    // Convenience overload for callers without an existing input type:
    // creates a fresh RGB32 input type for the given frame geometry.
    bool Open(const std::wstring& path,
              std::uint32_t width, std::uint32_t height,
              std::uint32_t frameRateNumerator, std::uint32_t frameRateDenominator,
              std::uint32_t bitrate, HRESULT* errorHr);

    bool Open(const std::wstring& path, IMFMediaType* inputType,
              std::uint32_t width, std::uint32_t height,
              std::uint32_t frameRateNumerator, std::uint32_t frameRateDenominator,
              std::uint32_t bitrate, HRESULT* errorHr, bool beginWriting = true);

    // Adds a compressed-audio passthrough stream (output type copied from
    // the input type). Must be called before Begin() when Open was called
    // with beginWriting=false.
    bool AddPassthroughAudioStream(IMFMediaType* inputType, HRESULT* errorHr);

    bool Begin(HRESULT* errorHr);

    bool HasAudioStream() const { return hasAudio_; }

    HRESULT WriteAudioSample(IMFSample* sample)
    {
        return (hasAudio_ && writer_ && sample) ? writer_->WriteSample(audioStream_, sample) : E_INVALIDARG;
    }

    // Writes one tightly packed 4-byte-per-pixel frame.
    HRESULT WriteFrame(const std::uint8_t* bgra, std::uint32_t width, std::uint32_t height,
                       LONGLONG timestamp, LONGLONG duration);

    HRESULT Finalize()
    {
        return writer_ ? writer_->Finalize() : E_FAIL;
    }

    void Close()
    {
        writer_.Reset();
        stream_ = 0;
        audioStream_ = 0;
        hasAudio_ = false;
        began_ = false;
    }

private:
    Microsoft::WRL::ComPtr<IMFSinkWriter> writer_;
    DWORD stream_ = 0;
    DWORD audioStream_ = 0;
    bool hasAudio_ = false;
    bool began_ = false;
};

}  // namespace ArtifactCore::MediaFoundationSupport
