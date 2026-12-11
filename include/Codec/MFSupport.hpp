#pragma once

// Shared Windows Media Foundation helpers used by both ArtifactCore
// (MFFrameExtractor) and the standalone ArtifactProxyWorker. This is a
// plain header (not a C++ module interface) so the non-module worker TU
// can include it. Implementations are inline: the only duplicate cost is
// compiling this one small unit into each consumer, which is accepted
// until/unless a tiny static library becomes worthwhile.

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
inline QString CodecNameForSubtype(const GUID& subtype)
{
    if (IsEqualGUID(subtype, MFVideoFormat_H264)) return QStringLiteral("h264");
    if (IsEqualGUID(subtype, MFVideoFormat_HEVC)) return QStringLiteral("hevc");
    if (IsEqualGUID(subtype, MFVideoFormat_H265)) return QStringLiteral("hevc");
    if (IsEqualGUID(subtype, MFVideoFormat_VP80)) return QStringLiteral("vp8");
    if (IsEqualGUID(subtype, MFVideoFormat_VP90)) return QStringLiteral("vp9");
    if (IsEqualGUID(subtype, MFVideoFormat_AV1)) return QStringLiteral("av1");
    if (IsEqualGUID(subtype, MFVideoFormat_MPEG2)) return QStringLiteral("mpeg2");
    if (IsEqualGUID(subtype, MFVideoFormat_MP4V)) return QStringLiteral("mpeg4");
    if (IsEqualGUID(subtype, MFVideoFormat_MP4S)) return QStringLiteral("mpeg4");
    if (IsEqualGUID(subtype, MFVideoFormat_H263)) return QStringLiteral("h263");
    if (IsEqualGUID(subtype, MFVideoFormat_WMV2)) return QStringLiteral("wmv2");
    if (IsEqualGUID(subtype, MFVideoFormat_WMV3)) return QStringLiteral("wmv3");
    if (IsEqualGUID(subtype, MFVideoFormat_WVC1)) return QStringLiteral("vc1");
    if (IsEqualGUID(subtype, MFVideoFormat_MJPG)) return QStringLiteral("mjpeg");
    return QString();
}

// RAII owner for CoInitializeEx + MFStartup on the current thread.
// RPC_E_CHANGED_MODE means COM was already initialized by the caller;
// that initialization is not ours to undo, so nothing is uninitialized.
class Session {
public:
    Session()
    {
        coInitializeHr_ = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        comInitialized_ = SUCCEEDED(coInitializeHr_);
        if (FAILED(coInitializeHr_) && coInitializeHr_ != RPC_E_CHANGED_MODE) {
            return;
        }
        mfStartupHr_ = ::MFStartup(MF_VERSION, MFSTARTUP_FULL);
        mfInitialized_ = SUCCEEDED(mfStartupHr_);
    }

    ~Session()
    {
        if (mfInitialized_) {
            ::MFShutdown();
        }
        if (comInitialized_) {
            ::CoUninitialize();
        }
    }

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
inline void ResizeNearestBGRARow(const std::uint8_t* source, int sourceWidth, int sourceHeight,
                                 int sourceStride, std::uint8_t* destinationRow, int destinationWidth,
                                 int destinationY, int destinationHeight, int destinationStride)
{
    (void)destinationStride;
    const int sourceY = std::min(sourceHeight - 1,
        static_cast<int>((static_cast<int64_t>(destinationY) * sourceHeight) / destinationHeight));
    const std::uint8_t* sourceRow = source + static_cast<size_t>(sourceY) * static_cast<size_t>(sourceStride);
    for (int x = 0; x < destinationWidth; ++x) {
        const int sourceX = std::min(sourceWidth - 1,
            static_cast<int>((static_cast<int64_t>(x) * sourceWidth) / destinationWidth));
        std::memcpy(destinationRow + static_cast<size_t>(x) * 4u,
                    sourceRow + static_cast<size_t>(sourceX) * 4u, 4u);
    }
}

inline void ResizeNearestBGRA(const std::uint8_t* source, int sourceWidth, int sourceHeight, int sourceStride,
                              std::uint8_t* destination, int destinationWidth, int destinationHeight,
                              int destinationStride)
{
    for (int y = 0; y < destinationHeight; ++y) {
        ResizeNearestBGRARow(source, sourceWidth, sourceHeight, sourceStride,
                             destination + static_cast<size_t>(y) * static_cast<size_t>(destinationStride),
                             destinationWidth, y, destinationHeight, destinationStride);
    }
}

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

    bool Open(const std::wstring& path, bool hardware, QString* error)
    {
        Close();
        if (error) {
            error->clear();
        }
        auto fail = [this, error](const QString& message) {
            Close();
            if (error) {
                *error = message;
            }
            return false;
        };

        Microsoft::WRL::ComPtr<IMFAttributes> attributes;
        HRESULT hr = ::MFCreateAttributes(&attributes, 2);
        if (FAILED(hr)) {
            return fail(QStringLiteral("MFCreateAttributes failed: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0')));
        }
        if (hardware) {
            attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
            attributes->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
        }

        hr = ::MFCreateSourceReaderFromURL(path.c_str(), attributes.Get(), &reader_);
        if (FAILED(hr)) {
            return fail(QStringLiteral("Failed to open video file: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0')));
        }

        hr = reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        if (FAILED(hr)) {
            return fail(QStringLiteral("SetStreamSelection(all streams) failed: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0')));
        }
        hr = reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);
        if (FAILED(hr)) {
            return fail(QStringLiteral("SetStreamSelection(video stream) failed: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0')));
        }

        // Best-effort: record the native (pre-conversion) subtype.
        {
            Microsoft::WRL::ComPtr<IMFMediaType> nativeType;
            if (SUCCEEDED(reader_->GetCurrentMediaType(
                    static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &nativeType))) {
                GUID nativeSubtype = GUID_NULL;
                if (SUCCEEDED(nativeType->GetGUID(MF_MT_SUBTYPE, &nativeSubtype))) {
                    codecName_ = CodecNameForSubtype(nativeSubtype);
                }
                UINT32 nativeRotation = 0;
                if (SUCCEEDED(nativeType->GetUINT32(MF_MT_VIDEO_ROTATION, &nativeRotation))) {
                    rotationDegrees_ = NormalizeRotationDegrees(static_cast<int>(nativeRotation));
                }
            }
        }

        Microsoft::WRL::ComPtr<IMFMediaType> outputType;
        hr = ::MFCreateMediaType(&outputType);
        if (FAILED(hr)) {
            return fail(QStringLiteral("MFCreateMediaType failed: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0')));
        }
        outputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outputType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);

        hr = reader_->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                           nullptr, outputType.Get());
        if (FAILED(hr)) {
            return fail(QStringLiteral("SetCurrentMediaType failed: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0')));
        }

        return ReadVideoInfo(error);
    }

    void Close()
    {
        reader_.Reset();
        width_ = 0;
        height_ = 0;
        frameRateNumerator_ = 30;
        frameRateDenominator_ = 1;
        frameRate_ = 0.0;
        duration_ = 0;
        codecName_.clear();
        rotationDegrees_ = 0;
    }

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

    HRESULT ReadNext(Microsoft::WRL::ComPtr<IMFSample>* sample, DWORD* flags, LONGLONG* timestamp) const
    {
        return reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                   0, nullptr, flags, timestamp,
                                   sample ? sample->ReleaseAndGetAddressOf() : nullptr);
    }

private:
    bool ReadVideoInfo(QString* error)
    {
        Microsoft::WRL::ComPtr<IMFMediaType> mediaType;
        HRESULT hr = reader_->GetCurrentMediaType(
            static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &mediaType);
        if (FAILED(hr)) {
            Close();
            if (error) {
                *error = QStringLiteral("Failed to get media type: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0'));
            }
            return false;
        }

        UINT32 width = 0;
        UINT32 height = 0;
        hr = ::MFGetAttributeSize(mediaType.Get(), MF_MT_FRAME_SIZE, &width, &height);
        if (FAILED(hr)) {
            Close();
            if (error) {
                *error = QStringLiteral("MFGetAttributeSize failed: 0x%1").arg(static_cast<quint32>(hr), 8, 16, QChar('0'));
            }
            return false;
        }
        width_ = static_cast<int>(width);
        height_ = static_cast<int>(height);

        // The post-conversion type is authoritative for rotation when it
        // carries the attribute; otherwise keep the native-type value.
        UINT32 rotation = 0;
        if (SUCCEEDED(mediaType->GetUINT32(MF_MT_VIDEO_ROTATION, &rotation))) {
            rotationDegrees_ = NormalizeRotationDegrees(static_cast<int>(rotation));
        }

        // Frame rate is best-effort here (30/1 default): some streams do
        // not carry it on the output type, and sequential consumers such
        // as the proxy worker previously tolerated that.
        UINT32 numerator = 0;
        UINT32 denominator = 0;
        if (SUCCEEDED(::MFGetAttributeRatio(mediaType.Get(), MF_MT_FRAME_RATE, &numerator, &denominator))
            && denominator > 0) {
            frameRateNumerator_ = numerator;
            frameRateDenominator_ = denominator;
            frameRate_ = static_cast<double>(numerator) / static_cast<double>(denominator);
        }

        PROPVARIANT var;
        ::PropVariantInit(&var);
        hr = reader_->GetPresentationAttribute(
            static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &var);
        if (SUCCEEDED(hr)) {
            duration_ = var.uhVal.QuadPart;
        }
        ::PropVariantClear(&var);
        return true;
    }

    Microsoft::WRL::ComPtr<IMFSourceReader> reader_;
    int width_ = 0;
    int height_ = 0;
    std::uint32_t frameRateNumerator_ = 30;
    std::uint32_t frameRateDenominator_ = 1;
    double frameRate_ = 0.0;
    int64_t duration_ = 0;
    QString codecName_;
    int rotationDegrees_ = 0;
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
              std::uint32_t bitrate, HRESULT* errorHr)
    {
        Microsoft::WRL::ComPtr<IMFMediaType> inputType;
        HRESULT hr = ::MFCreateMediaType(&inputType);
        if (FAILED(hr)) {
            if (errorHr) {
                *errorHr = hr;
            }
            return false;
        }
        inputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        inputType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        ::MFSetAttributeSize(inputType.Get(), MF_MT_FRAME_SIZE, width, height);
        ::MFSetAttributeRatio(inputType.Get(), MF_MT_FRAME_RATE, frameRateNumerator, frameRateDenominator);
        return Open(path, inputType.Get(), width, height,
                    frameRateNumerator, frameRateDenominator, bitrate, errorHr);
    }

    bool Open(const std::wstring& path, IMFMediaType* inputType,
              std::uint32_t width, std::uint32_t height,
              std::uint32_t frameRateNumerator, std::uint32_t frameRateDenominator,
              std::uint32_t bitrate, HRESULT* errorHr)
    {
        Close();
        auto fail = [this, errorHr](HRESULT hr) {
            Close();
            if (errorHr) {
                *errorHr = hr;
            }
            return false;
        };

        HRESULT hr = ::MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &writer_);
        if (FAILED(hr)) {
            return fail(hr);
        }

        Microsoft::WRL::ComPtr<IMFMediaType> outputType;
        hr = ::MFCreateMediaType(&outputType);
        if (FAILED(hr)) {
            return fail(hr);
        }
        outputType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outputType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        outputType->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
        outputType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        ::MFSetAttributeSize(outputType.Get(), MF_MT_FRAME_SIZE, width, height);
        ::MFSetAttributeRatio(outputType.Get(), MF_MT_FRAME_RATE, frameRateNumerator, frameRateDenominator);
        ::MFSetAttributeRatio(outputType.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        DWORD stream = 0;
        hr = writer_->AddStream(outputType.Get(), &stream);
        if (FAILED(hr)) {
            return fail(hr);
        }
        stream_ = stream;

        ::MFSetAttributeSize(inputType, MF_MT_FRAME_SIZE, width, height);
        ::MFSetAttributeRatio(inputType, MF_MT_FRAME_RATE, frameRateNumerator, frameRateDenominator);
        hr = writer_->SetInputMediaType(stream_, inputType, nullptr);
        if (FAILED(hr)) {
            return fail(hr);
        }

        hr = writer_->BeginWriting();
        if (FAILED(hr)) {
            return fail(hr);
        }
        return true;
    }

    // Writes one tightly packed 4-byte-per-pixel frame.
    HRESULT WriteFrame(const std::uint8_t* bgra, std::uint32_t width, std::uint32_t height,
                       LONGLONG timestamp, LONGLONG duration)
    {
        Microsoft::WRL::ComPtr<IMFMediaBuffer> buffer;
        HRESULT hr = ::MFCreateMemoryBuffer(width * height * 4, &buffer);
        if (FAILED(hr)) {
            return hr;
        }
        BYTE* destination = nullptr;
        DWORD maxLength = 0;
        DWORD currentLength = 0;
        hr = buffer->Lock(&destination, &maxLength, &currentLength);
        if (FAILED(hr)) {
            return hr;
        }
        std::memcpy(destination, bgra, static_cast<size_t>(width) * height * 4);
        buffer->SetCurrentLength(width * height * 4);
        buffer->Unlock();

        Microsoft::WRL::ComPtr<IMFSample> sample;
        hr = ::MFCreateSample(&sample);
        if (FAILED(hr)) {
            return hr;
        }
        sample->AddBuffer(buffer.Get());
        sample->SetSampleTime(timestamp);
        sample->SetSampleDuration(duration);
        return writer_->WriteSample(stream_, sample.Get());
    }

    HRESULT Finalize()
    {
        return writer_ ? writer_->Finalize() : E_FAIL;
    }

    void Close()
    {
        writer_.Reset();
        stream_ = 0;
    }

private:
    Microsoft::WRL::ComPtr<IMFSinkWriter> writer_;
    DWORD stream_ = 0;
};

}  // namespace ArtifactCore::MediaFoundationSupport
