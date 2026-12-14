#include <Codec/MFSupport.hpp>

namespace ArtifactCore::MediaFoundationSupport {

QString CodecNameForSubtype(const GUID& subtype)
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
    Session::Session()
    {
        coInitializeHr_ = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        comInitialized_ = SUCCEEDED(coInitializeHr_);
        if (FAILED(coInitializeHr_) && coInitializeHr_ != RPC_E_CHANGED_MODE) {
            return;
        }
        mfStartupHr_ = ::MFStartup(MF_VERSION, MFSTARTUP_FULL);
        mfInitialized_ = SUCCEEDED(mfStartupHr_);
    }
    Session::~Session()
    {
        if (mfInitialized_) {
            ::MFShutdown();
        }
        if (comInitialized_) {
            ::CoUninitialize();
        }
    }
void ResizeNearestBGRARow(const std::uint8_t* source, int sourceWidth, int sourceHeight,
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
void ResizeNearestBGRA(const std::uint8_t* source, int sourceWidth, int sourceHeight, int sourceStride,
                              std::uint8_t* destination, int destinationWidth, int destinationHeight,
                              int destinationStride)
{
    for (int y = 0; y < destinationHeight; ++y) {
        ResizeNearestBGRARow(source, sourceWidth, sourceHeight, sourceStride,
                             destination + static_cast<size_t>(y) * static_cast<size_t>(destinationStride),
                             destinationWidth, y, destinationHeight, destinationStride);
    }
}
    bool VideoReader::Open(const std::wstring& path, bool hardware, QString* error)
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
    void VideoReader::Close()
    {
        reader_.Reset();
        audioType_.Reset();
        width_ = 0;
        height_ = 0;
        frameRateNumerator_ = 30;
        frameRateDenominator_ = 1;
        frameRate_ = 0.0;
        duration_ = 0;
        codecName_.clear();
        rotationDegrees_ = 0;
        stride_ = 0;
    }
    HRESULT VideoReader::ReadNext(Microsoft::WRL::ComPtr<IMFSample>* sample, DWORD* flags, LONGLONG* timestamp) const
    {
        if (!reader_) {
            return E_FAIL;
        }
        return reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM),
                                   0, nullptr, flags, timestamp,
                                   sample ? sample->ReleaseAndGetAddressOf() : nullptr);
    }
    bool VideoReader::EnableAudioPassthrough()
    {
        audioType_.Reset();
        if (!reader_) {
            return false;
        }
        for (UINT32 index = 0;; ++index) {
            Microsoft::WRL::ComPtr<IMFMediaType> candidate;
            if (FAILED(reader_->GetNativeMediaType(
                    static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), index, &candidate))) {
                break;
            }
            GUID subtype = GUID_NULL;
            if (SUCCEEDED(candidate->GetGUID(MF_MT_SUBTYPE, &subtype))
                && IsEqualGUID(subtype, MFAudioFormat_AAC)) {
                audioType_ = candidate;
                break;
            }
        }
        if (!audioType_) {
            return false;
        }
        if (FAILED(reader_->SetStreamSelection(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE))) {
            audioType_.Reset();
            return false;
        }
        if (FAILED(reader_->SetCurrentMediaType(
                static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, audioType_.Get()))) {
            audioType_.Reset();
            reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), FALSE);
            return false;
        }
        return true;
    }
    HRESULT VideoReader::ReadNextAudio(Microsoft::WRL::ComPtr<IMFSample>* sample, DWORD* flags, LONGLONG* timestamp) const
    {
        if (!reader_) {
            return E_FAIL;
        }
        return reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM),
                                   0, nullptr, flags, timestamp,
                                   sample ? sample->ReleaseAndGetAddressOf() : nullptr);
    }
    bool VideoReader::ReadVideoInfo(QString* error)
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

        // Decoded rows may be padded to a decoder stride; fall back to
        // tightly packed width*4 when the attribute is absent/invalid.
        stride_ = static_cast<int>(width) * 4;
        UINT32 strideValue = 0;
        if (SUCCEEDED(mediaType.Get()->GetUINT32(MF_MT_DEFAULT_STRIDE, &strideValue))) {
            int stride = static_cast<int>(strideValue);
            if (stride < 0) {
                stride = -stride;
            }
            if (stride >= stride_) {
                stride_ = stride;
            }
        }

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
        if (SUCCEEDED(hr) && var.vt == VT_I8) {
            duration_ = var.uhVal.QuadPart;
        }
        ::PropVariantClear(&var);
        return true;
    }
    bool H264Writer::Open(const std::wstring& path,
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
    bool H264Writer::Open(const std::wstring& path, IMFMediaType* inputType,
              std::uint32_t width, std::uint32_t height,
              std::uint32_t frameRateNumerator, std::uint32_t frameRateDenominator,
              std::uint32_t bitrate, HRESULT* errorHr, bool beginWriting)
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

        if (beginWriting) {
            hr = writer_->BeginWriting();
            if (FAILED(hr)) {
                return fail(hr);
            }
            began_ = true;
        }
        return true;
    }
    bool H264Writer::AddPassthroughAudioStream(IMFMediaType* inputType, HRESULT* errorHr)
    {
        auto fail = [this, errorHr](HRESULT hr) {
            if (errorHr) {
                *errorHr = hr;
            }
            return false;
        };
        if (!writer_ || began_ || hasAudio_ || !inputType) {
            return fail(E_FAIL);
        }

        Microsoft::WRL::ComPtr<IMFMediaType> outputType;
        HRESULT hr = ::MFCreateMediaType(&outputType);
        if (FAILED(hr)) {
            return fail(hr);
        }
        hr = inputType->CopyAllItems(outputType.Get());
        if (FAILED(hr)) {
            return fail(hr);
        }

        DWORD stream = 0;
        hr = writer_->AddStream(outputType.Get(), &stream);
        if (FAILED(hr)) {
            return fail(hr);
        }
        hr = writer_->SetInputMediaType(stream, inputType, nullptr);
        if (FAILED(hr)) {
            return fail(hr);
        }
        audioStream_ = stream;
        hasAudio_ = true;
        return true;
    }
    bool H264Writer::Begin(HRESULT* errorHr)
    {
        if (began_) {
            return true;
        }
        if (!writer_) {
            if (errorHr) {
                *errorHr = E_FAIL;
            }
            return false;
        }
        const HRESULT hr = writer_->BeginWriting();
        if (FAILED(hr)) {
            if (errorHr) {
                *errorHr = hr;
            }
            return false;
        }
        began_ = true;
        return true;
    }
    HRESULT H264Writer::WriteFrame(const std::uint8_t* bgra, std::uint32_t width, std::uint32_t height,
                       LONGLONG timestamp, LONGLONG duration)
    {
        if (!writer_ || !began_ || !bgra) {
            return E_INVALIDARG;
        }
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

}  // namespace ArtifactCore::MediaFoundationSupport
