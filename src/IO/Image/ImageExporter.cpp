module;
#include <utility>
#include <QImage>
#include <QString>
#include <QFuture>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QByteArray>
#include <QRandomGenerator>
#include <QObject>
#include <wobjectimpl.h>
#include <OpenImageIO/imageio.h>
#include <OpenImageIO/imagebuf.h>
#include <OpenImageIO/imagebufalgo.h>
#include <array>
#include <future>
#include <memory>
#include <cmath>
#include <thread>
#include <vector>
#include <algorithm>

module IO.ImageExporter;

import Image.ExportOptions;
import Image.Utils;
import Image.Cryptomatte.Image;
import Image.Cryptomatte.Pixel;
import Image.MultiChannelImage;
import Image.ImageF32x4_RGBA;
import Memory.SharedPtr;
import Core.Parallel;
import Color.TransferFunction;

namespace ArtifactCore {

namespace {

ImageExportResult makeError(const QString& stage, const QString& message)
{
    ImageExportResult result;
    result.success = false;
    result.errorStage = stage;
    result.errorMessage = message;
    return result;
}

bool transferFunctionFromName(QString name, TransferFunction& transfer)
{
    name = name.trimmed().toLower();
    if (name == QLatin1String("linear")) transfer = TransferFunction::Linear;
    else if (name == QLatin1String("srgb")) transfer = TransferFunction::sRGB;
    else if (name == QLatin1String("gamma22")) transfer = TransferFunction::Gamma22;
    else if (name == QLatin1String("gamma24")) transfer = TransferFunction::Gamma24;
    else if (name == QLatin1String("gamma26")) transfer = TransferFunction::Gamma26;
    else if (name == QLatin1String("rec709")) transfer = TransferFunction::Rec709;
    else if (name == QLatin1String("rec2020") ||
             name == QLatin1String("rec2020_10")) {
        transfer = TransferFunction::Rec2020_10;
    }
    else if (name == QLatin1String("pq") || name == QLatin1String("st2084")) {
        transfer = TransferFunction::Rec2084_PQ;
    }
    else if (name == QLatin1String("hlg")) transfer = TransferFunction::HLG;
    else if (name == QLatin1String("acescc")) transfer = TransferFunction::ACEScc;
    else if (name == QLatin1String("acescct")) transfer = TransferFunction::ACEScct;
    else if (name == QLatin1String("davinciintermediate") ||
             name == QLatin1String("davinci_intermediate")) {
        transfer = TransferFunction::DaVinciIntermediate;
    }
    else if (name == QLatin1String("slog3") ||
             name == QLatin1String("sony_slog3")) {
        transfer = TransferFunction::SonySLog3;
    }
    else if (name == QLatin1String("cineon") ||
             name == QLatin1String("kodaklog") ||
             name == QLatin1String("cineonlog")) {
        transfer = TransferFunction::Cineon;
    }
    else if (name == QLatin1String("canonlog2") ||
             name == QLatin1String("canon_log2")) {
        transfer = TransferFunction::CanonLog2;
    }
    else if (name == QLatin1String("canonlog3") ||
             name == QLatin1String("canon_log3")) {
        transfer = TransferFunction::CanonLog3;
    }
    else return false;
    return true;
}

ImageExportResult resolveTransferFunctions(const ImageExportOptions& options,
                                           TransferFunction& input,
                                           TransferFunction& output)
{
    if (options.outputTransferFunction.trimmed().isEmpty()) {
        input = TransferFunction::Linear;
        output = TransferFunction::Linear;
        return {true, {}, {}};
    }
    if (options.inputTransferFunction.trimmed().isEmpty()) {
        return makeError("color.transfer", "An input transfer function is required when output transfer encoding is enabled.");
    }
    if (!transferFunctionFromName(options.inputTransferFunction, input)) {
        return makeError("color.transfer", "Unknown input transfer function: " + options.inputTransferFunction);
    }
    if (!transferFunctionFromName(options.outputTransferFunction, output)) {
        return makeError("color.transfer", "Unknown output transfer function: " + options.outputTransferFunction);
    }
    return {true, {}, {}};
}

void convertRgbTransfer(float* pixels, std::size_t pixelCount, int channels,
                        TransferFunction input, TransferFunction output)
{
    for (std::size_t pixel = 0; pixel < pixelCount; ++pixel) {
        float* rgba = pixels + pixel * static_cast<std::size_t>(channels);
        for (int channel = 0; channel < 3; ++channel) {
            rgba[channel] = ColorTransferFunction::encode(
                ColorTransferFunction::decode(rgba[channel], input), output);
        }
    }
}

void setTransferMetadata(OIIO::ImageSpec& spec,
                         const ImageExportOptions& options,
                         const QString& filePath,
                         TransferFunction outputTransfer)
{
    if (!options.outputTransferFunction.trimmed().isEmpty()) {
        spec.attribute("TransferFunction",
                       options.outputTransferFunction.trimmed().toUtf8().constData());
    }
    if (QFileInfo(filePath).suffix().compare(QStringLiteral("dpx"),
                                             Qt::CaseInsensitive) == 0 &&
        outputTransfer == TransferFunction::Cineon) {
        // DPX stores its transfer characteristic in a standard header field;
        // arbitrary OIIO string attributes are not preserved by the DPX writer.
        spec.set_colorspace("KodakLog");
        spec.attribute("dpx:Transfer", "Logarithmic");
    }
}

bool applyICCProfile(OIIO::ImageSpec& spec, const ImageExportOptions& options,
                     QString* errorMessage)
{
    QByteArray profile = options.iccProfileData;
    if (profile.isEmpty() && !options.iccProfilePath.trimmed().isEmpty()) {
        QFile file(options.iccProfilePath.trimmed());
        if (!file.open(QIODevice::ReadOnly)) {
            if (errorMessage) {
                *errorMessage = QStringLiteral("Could not read ICC profile: ") +
                                file.errorString();
            }
            return false;
        }
        profile = file.readAll();
    }
    if (profile.isEmpty()) {
        return true;
    }

    if (profile.size() > std::numeric_limits<int>::max()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("ICC profile is too large.");
        }
        return false;
    }

    // ICCProfile is a uint8 array attribute. The array length belongs in the
    // TypeDesc; passing the byte count as an attribute argument is ambiguous
    // on current OIIO versions and only retains validation without embedding.
    const OIIO::TypeDesc profileType(
        OIIO::TypeDesc::UINT8, static_cast<int>(profile.size()));
    spec.attribute("ICCProfile", profileType, profile.constData());
    return true;
}

QString makeTemporaryPathNear(const QString& filePath)
{
    QFileInfo info(filePath);
    QString baseName = info.fileName();
    if (baseName.isEmpty()) {
        baseName = "export_image";
    }
    const QString stamp = QString::number(QDateTime::currentMSecsSinceEpoch());
    const quint32 salt = QRandomGenerator::global()->generate();
    QString tempName = info.completeBaseName();
    if (tempName.isEmpty()) {
        tempName = baseName;
    }
    tempName += ".tmp." + stamp + "." + QString::number(salt);
    const QString suffix = info.suffix();
    if (!suffix.isEmpty()) {
        tempName += "." + suffix;
    }
    return info.dir().filePath(tempName);
}

OIIO::TypeDesc resolveWriteType(const QString& filePath, const ImageExportOptions& options)
{
    OIIO::TypeDesc type = options.dataType;
    if (type == OIIO::TypeDesc::UNKNOWN) {
        type = OIIO::TypeDesc::UINT8;
    }

    const QString suffix = QFileInfo(filePath).suffix().toLower();
    // EXR cannot store 8-bit, so promote rather than fail.
    if (suffix == QStringLiteral("exr") && type == OIIO::TypeDesc::UINT8) {
        type = OIIO::TypeDesc::FLOAT;
    }
    // HALF is kept as-is: 16-bit EXR / TIFF output is a valid deliverable and
    // halving the file size is the usual reason to ask for it. Earlier revisions
    // promoted HALF to FLOAT unconditionally, which made a 16-bit request
    // silently produce a 32-bit file.
    return type;
}

ImageExportResult prepareImageForEncoding(const QImage& src, const ImageExportOptions& options, QImage& converted)
{
    if (src.isNull()) {
        return makeError("prepare", "Source image is null.");
    }

    converted = src.convertToFormat(QImage::Format_RGBA8888);
    if (converted.isNull()) {
        return makeError("prepare", "Failed to convert image to RGBA8888.");
    }

    return ImageExportResult{true, {}, {}};
}

ImageExportResult encodeImageToPath(const QImage& imageRGBA8,
                                    const QString& filePath,
                                    const ImageExportOptions& options)
{
    using namespace OIIO;
    const QByteArray filePathUtf8 = filePath.toUtf8();
    std::unique_ptr<ImageOutput> out = ImageOutput::create(filePathUtf8.constData());
    if (!out) {
        return makeError("encode.create", "Could not create ImageOutput for: " + filePath);
    }

    ImageSpec spec = makeSpec(imageRGBA8.width(), imageRGBA8.height(), options);
    spec.nchannels = 4;
    spec.channelnames = {"R", "G", "B", "A"};
    // QImage::Format_RGBA8888 stores unassociated (straight) alpha. Tell OIIO
    // not to divide RGB by alpha again when writing formats such as PNG.
    spec.attribute("oiio:UnassociatedAlpha", 1);
    const TypeDesc writeType = resolveWriteType(filePath, options);
    spec.format = writeType;
    TransferFunction inputTransfer = TransferFunction::Linear;
    TransferFunction outputTransfer = TransferFunction::Linear;
    const ImageExportResult transferResult =
        resolveTransferFunctions(options, inputTransfer, outputTransfer);
    if (!transferResult.success) return transferResult;
    setTransferMetadata(spec, options, filePath, outputTransfer);
    QString iccError;
    if (!applyICCProfile(spec, options, &iccError)) {
        return makeError("encode.metadata", iccError);
    }

    if (!out->open(filePathUtf8.constData(), spec)) {
        return makeError("encode.open", "Could not open output: " + QString::fromUtf8(out->geterror()));
    }

    std::vector<float> pixelsF32;
    const void* writeData = nullptr;

    if (writeType != TypeDesc::UINT8 ||
        !options.outputTransferFunction.trimmed().isEmpty()) {
        pixelsF32.resize(static_cast<std::size_t>(imageRGBA8.width()) * static_cast<std::size_t>(imageRGBA8.height()) * 4);

        const auto* src = imageRGBA8.constBits();
        const std::size_t pixelCount = static_cast<std::size_t>(imageRGBA8.width()) * static_cast<std::size_t>(imageRGBA8.height());
        const int width = imageRGBA8.width();
        const int height = imageRGBA8.height();
        Parallel::For(0, height, pixelCount, [&](int y) {
            const std::size_t rowStart = static_cast<std::size_t>(y) * width;
            for (int x = 0; x < width; ++x) {
                const std::size_t i = rowStart + x;
                const std::size_t si = i * 4;
                const std::size_t di = i * 4;
                pixelsF32[di + 0] = static_cast<float>(src[si + 0]) / 255.0f;
                pixelsF32[di + 1] = static_cast<float>(src[si + 1]) / 255.0f;
                pixelsF32[di + 2] = static_cast<float>(src[si + 2]) / 255.0f;
                pixelsF32[di + 3] = static_cast<float>(src[si + 3]) / 255.0f;
            }
        });
        if (!options.outputTransferFunction.trimmed().isEmpty()) {
            convertRgbTransfer(pixelsF32.data(), pixelCount, 4,
                               inputTransfer, outputTransfer);
        }
        writeData = pixelsF32.data();
    } else {
        writeData = imageRGBA8.constBits();
    }

    const bool floatInput = writeType != TypeDesc::UINT8 ||
        !options.outputTransferFunction.trimmed().isEmpty();
    const TypeDesc inputType = floatInput ? TypeDesc::FLOAT : TypeDesc::UINT8;
    if (!out->write_image(inputType, writeData)) {
        const QString err = QString::fromUtf8(out->geterror());
        out->close();
        return makeError("encode.write", "Could not write image: " + err);
    }

    if (!out->close()) {
        return makeError("encode.close", "Failed to close output: " + QString::fromUtf8(out->geterror()));
    }

    return ImageExportResult{true, {}, {}};
}

ImageExportResult encodeImageBufToPath(const OIIO::ImageBuf& imageBuf,
                                       const QString& filePath,
                                       const ImageExportOptions& options)
{
    using namespace OIIO;

    const ImageSpec& inSpec = imageBuf.spec();
    if (inSpec.width <= 0 || inSpec.height <= 0) {
        return makeError("prepare", "Input ImageBuf is empty.");
    }
    if (inSpec.nchannels < 3) {
        return makeError("prepare", "Input ImageBuf must have at least 3 channels.");
    }

    const QByteArray filePathUtf8 = filePath.toUtf8();
    std::unique_ptr<ImageOutput> out = ImageOutput::create(filePathUtf8.constData());
    if (!out) {
        return makeError("encode.create", "Could not create ImageOutput for: " + filePath);
    }

    ImageSpec spec = makeSpec(inSpec.width, inSpec.height, options);
    spec.nchannels = std::min(4, std::max(3, inSpec.nchannels));
    const int channels = spec.nchannels;
    spec.channelnames = (spec.nchannels == 4)
        ? std::vector<std::string>{"R", "G", "B", "A"}
        : std::vector<std::string>{"R", "G", "B"};
    std::array<int, 4> channelOrder{-1, -1, -1, -1};
    const char* canonicalNames[] = {"r", "g", "b", "a"};
    for (int channel = 0; channel < channels; ++channel) {
        for (int candidate = 0;
             candidate < inSpec.nchannels &&
             candidate < static_cast<int>(inSpec.channelnames.size());
             ++candidate) {
            const QString name = QString::fromStdString(
                inSpec.channelnames[static_cast<std::size_t>(candidate)])
                                     .toLower();
            if (name == QLatin1String(canonicalNames[channel]) ||
                (channel == 0 && name.endsWith(QLatin1String(".r"))) ||
                (channel == 1 && name.endsWith(QLatin1String(".g"))) ||
                (channel == 2 && name.endsWith(QLatin1String(".b"))) ||
                (channel == 3 && name.endsWith(QLatin1String(".a")))) {
                channelOrder[static_cast<std::size_t>(channel)] = candidate;
                break;
            }
        }
    }
    if (channelOrder[0] < 0 || channelOrder[1] < 0 || channelOrder[2] < 0) {
        channelOrder[0] = 0;
        channelOrder[1] = 1;
        channelOrder[2] = 2;
    }
    if (channels == 4 && channelOrder[3] < 0 && inSpec.nchannels >= 4)
        channelOrder[3] = 3;
    const std::array<float, 4> channelValues{0.0f, 0.0f, 0.0f, 1.0f};
    const ImageBuf orderedImage = ImageBufAlgo::channels(
        imageBuf, channels, channelOrder, channelValues);
    if (orderedImage.has_error()) {
        return makeError("encode.channels", QString::fromUtf8(orderedImage.geterror()));
    }

    // Preserve unassociated alpha for formats whose writer assumes premultiplied input.
    if (spec.nchannels == 4) {
        spec.attribute("oiio:UnassociatedAlpha", 1);
    }
    const TypeDesc writeType = resolveWriteType(filePath, options);
    spec.format = writeType;
    TransferFunction inputTransfer = TransferFunction::Linear;
    TransferFunction outputTransfer = TransferFunction::Linear;
    const ImageExportResult transferResult =
        resolveTransferFunctions(options, inputTransfer, outputTransfer);
    if (!transferResult.success) return transferResult;
    setTransferMetadata(spec, options, filePath, outputTransfer);
    QString iccError;
    if (!applyICCProfile(spec, options, &iccError)) {
        return makeError("encode.metadata", iccError);
    }

    if (!out->open(filePathUtf8.constData(), spec)) {
        return makeError("encode.open", "Could not open output: " + QString::fromUtf8(out->geterror()));
    }

    const std::size_t pixelCount = static_cast<std::size_t>(spec.width) * static_cast<std::size_t>(spec.height);

    const bool convertTransfer = !options.outputTransferFunction.trimmed().isEmpty();
    const TypeDesc readType = convertTransfer ? TypeDesc::FLOAT : spec.format;
    const std::size_t bytesPerPixel = static_cast<std::size_t>(channels) * static_cast<std::size_t>(readType.size());
    std::vector<unsigned char> packed(pixelCount * bytesPerPixel);
    std::vector<float> floatPixels;
    void* pixelData = packed.data();
    if (convertTransfer) {
        floatPixels.resize(pixelCount * static_cast<std::size_t>(channels));
        pixelData = floatPixels.data();
    }

    if (!orderedImage.get_pixels(ROI::All(), readType, pixelData)) {
        out->close();
        return makeError("encode.readpixels", "Failed to read pixels from ImageBuf.");
    }

    if (convertTransfer) {
        convertRgbTransfer(floatPixels.data(), pixelCount, channels,
                           inputTransfer, outputTransfer);
    }

    if (!out->write_image(readType, pixelData)) {
        const QString err = QString::fromUtf8(out->geterror());
        out->close();
        return makeError("encode.write", "Could not write image: " + err);
    }

    if (!out->close()) {
        return makeError("encode.close", "Failed to close output: " + QString::fromUtf8(out->geterror()));
    }

    return ImageExportResult{true, {}, {}};
}

// Replaces finalPath with tempPath as close to atomically as the platform allows.
//
// The earlier version removed finalPath first and then renamed. A failure between the
// two (interrupted process, full disk, antivirus lock) left the caller with neither
// the previous deliverable nor the new one. Instead the previous file is moved aside
// to a sibling backup, the rename is attempted, and the backup is only deleted once
// the new file is in place; any failure puts the original back.
ImageExportResult commitAtomically(const QString& tempPath, const QString& finalPath)
{
    QFileInfo finalInfo(finalPath);
    QDir dir = finalInfo.dir();
    if (!dir.exists() && !dir.mkpath(".")) {
        return makeError("commit.mkdir", "Failed to create output directory: " + dir.absolutePath());
    }

    const bool hadExisting = QFile::exists(finalPath);
    QString backupPath;
    if (hadExisting) {
        backupPath = finalPath + QStringLiteral(".artifact-previous");
        // A stale backup from an earlier crash must not block this attempt.
        if (QFile::exists(backupPath) && !QFile::remove(backupPath)) {
            return makeError("commit.backup",
                             "Failed to clear a stale backup file: " + backupPath);
        }
        if (!QFile::rename(finalPath, backupPath)) {
            return makeError("commit.backup",
                             "Failed to move the existing file aside: " + finalPath);
        }
    }

    if (!QFile::rename(tempPath, finalPath)) {
        const QString why = QFile(tempPath).errorString();
        if (hadExisting) {
            // Put the previous deliverable back so a failed render never costs the
            // user an existing file.
            QFile::rename(backupPath, finalPath);
        }
        return makeError("commit.rename", "Atomic rename failed from '" + tempPath + "' to '" + finalPath + "': " + why);
    }

    if (hadExisting && QFile::exists(backupPath)) {
        QFile::remove(backupPath);
    }
    return ImageExportResult{true, {}, {}};
}

} // namespace

class ImageExporter::Impl {
public:
    Impl() {}
    ~Impl() {}
};

W_OBJECT_IMPL(ImageExporter)

ImageExporter::ImageExporter(QObject* parent)
    : QObject(parent), impl_(std::make_unique<Impl>())
{
}

ImageExporter::~ImageExporter()
{
}

ImageExportResult ImageExporter::write(const QImage& image, const QString& filePath, const ImageExportOptions& options)
{
    if (filePath.isEmpty()) {
        return makeError("validate", "Output path is empty.");
    }

    QImage converted;
    ImageExportResult prep = prepareImageForEncoding(image, options, converted);
    if (!prep.success) {
        return prep;
    }

    const QString tempPath = makeTemporaryPathNear(filePath);
    ImageExportResult encoded = encodeImageToPath(converted, tempPath, options);
    if (!encoded.success) {
        QFile::remove(tempPath);
        return encoded;
    }

    ImageExportResult committed = commitAtomically(tempPath, filePath);
    if (!committed.success) {
        QFile::remove(tempPath);
        return committed;
    }

    return ImageExportResult{true, {}, {}};
}

ImageExportResult ImageExporter::write(const ImageF32x4_RGBA& image, const QString& filePath, const ImageExportOptions& options)
{
    if (filePath.isEmpty()) {
        return makeError("validate", "Output path is empty.");
    }
    if (image.isEmpty()) {
        return makeError("validate", "Input image is empty.");
    }

    const float* pixels = image.rgba32fData();
    if (!pixels) {
        return makeError("validate", "Input image has no pixel storage.");
    }

    // rgba32fData() is canonical B,G,R,A and tightly packed, so the OIIO buffer
    // is filled channel by channel instead of aliasing the CV_32FC4 storage.
    // The caller keeps the float precision: nothing here rounds to 8-bit.
    const int width = image.width();
    const int height = image.height();
    const std::size_t pixelCount = static_cast<std::size_t>(width) *
                                   static_cast<std::size_t>(height);
    std::vector<float> rgba(pixelCount * 4u);
    for (std::size_t i = 0; i < pixelCount; ++i) {
        const std::size_t src = i * 4u;
        const std::size_t dst = i * 4u;
        rgba[dst + 0] = pixels[src + 2];
        rgba[dst + 1] = pixels[src + 1];
        rgba[dst + 2] = pixels[src + 0];
        rgba[dst + 3] = pixels[src + 3];
    }

    OIIO::ImageSpec spec(width, height, 4, OIIO::TypeDesc::FLOAT);
    spec.channelnames = {"R", "G", "B", "A"};
    OIIO::ImageBuf buffer(spec, rgba.data());
    return write(buffer, filePath, options);
}

ImageExportResult ImageExporter::write(const OIIO::ImageBuf& image, const QString& filePath, const ImageExportOptions& options)
{
    if (filePath.isEmpty()) {
        return makeError("validate", "Output path is empty.");
    }

    const QString tempPath = makeTemporaryPathNear(filePath);
    ImageExportResult encoded = encodeImageBufToPath(image, tempPath, options);
    if (!encoded.success) {
        QFile::remove(tempPath);
        return encoded;
    }

    ImageExportResult committed = commitAtomically(tempPath, filePath);
    if (!committed.success) {
        QFile::remove(tempPath);
        return committed;
    }

    return ImageExportResult{true, {}, {}};
}

std::future<ImageExportResult> ImageExporter::writeAsync(const OIIO::ImageBuf& image, const QString& filePath, const ImageExportOptions& options)
{
    auto promise = makeShared<std::promise<ImageExportResult>>();
    std::future<ImageExportResult> future = promise->get_future();
    auto imageCopy = makeShared<OIIO::ImageBuf>();
    imageCopy->copy(image);

    std::thread([this, imageCopy, filePath, options, promise]() {
        ImageExportResult result = write(*imageCopy, filePath, options);
        promise->set_value(result);
    }).detach();

    return future;
}

std::future<ImageExportResult> ImageExporter::writeAsync(const QImage& image, const QString& filePath, const ImageExportOptions& options)
{
    auto promise = makeShared<std::promise<ImageExportResult>>();
    std::future<ImageExportResult> future = promise->get_future();

    std::thread([this, image, filePath, options, promise]() {
        ImageExportResult result = write(image, filePath, options);
        promise->set_value(result);
    }).detach();

    return future;
}

namespace {
QString channelTypeToOIIOName(ChannelType type) {
    switch (type) {
    case ChannelType::Red: return QStringLiteral("R");
    case ChannelType::Green: return QStringLiteral("G");
    case ChannelType::Blue: return QStringLiteral("B");
    case ChannelType::Alpha: return QStringLiteral("A");
    case ChannelType::Depth: return QStringLiteral("Depth");
    case ChannelType::NormalX: return QStringLiteral("Normal.X");
    case ChannelType::NormalY: return QStringLiteral("Normal.Y");
    case ChannelType::NormalZ: return QStringLiteral("Normal.Z");
    case ChannelType::VelocityX: return QStringLiteral("Velocity.X");
    case ChannelType::VelocityY: return QStringLiteral("Velocity.Y");
    case ChannelType::ObjectId: return QStringLiteral("ObjectId");
    case ChannelType::MaterialId: return QStringLiteral("MaterialId");
    case ChannelType::AlbedoR: return QStringLiteral("Albedo.R");
    case ChannelType::AlbedoG: return QStringLiteral("Albedo.G");
    case ChannelType::AlbedoB: return QStringLiteral("Albedo.B");
    case ChannelType::Emission: return QStringLiteral("Emission");
    case ChannelType::PositionX: return QStringLiteral("Position.X");
    case ChannelType::PositionY: return QStringLiteral("Position.Y");
    case ChannelType::PositionZ: return QStringLiteral("Position.Z");
    case ChannelType::U: return QStringLiteral("UV.U");
    case ChannelType::V: return QStringLiteral("UV.V");
    case ChannelType::Custom: return QStringLiteral("Custom");
    default: return QStringLiteral("Unknown");
    }
}

void applyStringAttributes(OIIO::ImageSpec& spec,
                           const ArtifactCore::ImageExportOptions& options) {
    if (!options.creator.trimmed().isEmpty()) {
        spec.attribute("Software", options.creator.toUtf8().constData());
    }
    if (!options.copyright.trimmed().isEmpty()) {
        spec.attribute("Copyright", options.copyright.toUtf8().constData());
    }
    for (auto it = options.stringAttributes.constBegin();
         it != options.stringAttributes.constEnd(); ++it) {
        if (it.key().trimmed().isEmpty()) {
            continue;
        }
        spec.attribute(it.key().toUtf8().constData(), it.value().toUtf8().constData());
    }
}

struct CryptomatteLayerAttribute {
    QString prefix;
    int ranks = 0;
    QByteArray manifest;
};

// Specification metadata key: first seven lowercase hex digits of the layer
// name's ID float bits (the eighth digit is dropped).
QString cryptomatteMetadataKey(const QString& layerName)
{
    return QString::number(ArtifactCore::Image::Cryptomatte::CryptoSample::nameToId(layerName), 16)
        .rightJustified(8, QLatin1Char('0')).left(7);
}
} // namespace

ImageExportResult ImageExporter::writeMultiChannel(const MultiChannelImage& multiImage, const QString& filePath, const ImageExportOptions& options,
                                                   const Image::Cryptomatte::CryptoImage* cryptomatteObject,
                                                   const Image::Cryptomatte::CryptoImage* cryptomatteMaterial)
{
    using namespace OIIO;
    if (multiImage.isEmpty()) {
        return makeError("validate", "MultiChannelImage is empty.");
    }
    const int width = multiImage.width();
    const int height = multiImage.height();
    const size_t pixelCount = static_cast<size_t>(width) * height;

    // Collect enabled channels with their OIIO names
    const auto types = multiImage.channelTypes();
    std::vector<QString> channelNames;
    std::vector<SharedPtr<const VideoChannel>> channelData;
    std::vector<int> syntheticChannelIndices;
    for (const auto& type : types) {
        auto ch = multiImage.getChannel(type);
        if (!ch || !ch->data()) continue;
        if (ch->size() != pixelCount) {
            return makeError(
                "validate",
                QStringLiteral("Channel %1 has %2 samples; expected %3.")
                    .arg(channelTypeToOIIOName(type))
                    .arg(static_cast<qulonglong>(ch->size()))
                    .arg(static_cast<qulonglong>(pixelCount)));
        }
        channelNames.push_back(channelTypeToOIIOName(type));
        channelData.push_back(ch);
        syntheticChannelIndices.push_back(-1);
    }

    std::vector<std::vector<float>> syntheticStorage;
    std::vector<CryptomatteLayerAttribute> cryptomatteAttributes;
    // Specification-shaped Cryptomatte layers are appended only from ranked
    // CryptoImage data supplied by the caller. The former draft synthesis
    // (single ObjectId channel + alpha coverage under hardcoded metadata
    // keys) could never produce ranked pairs and is removed; callers that
    // previously relied on stringAttributes keys get no cryptomatte channels.
    auto appendCryptomatteChannels =
        [&](const Image::Cryptomatte::CryptoImage* image, const QString& layerName) {
            if (!image || image->width() != width || image->height() != height) {
                return;
            }
            constexpr const char* kSuffixes[] = {"red", "green", "blue", "alpha"};
            int ranks = std::clamp(image->maxRank(), 1, 8);
            cryptomatteAttributes.push_back(
                CryptomatteLayerAttribute{layerName, ranks, image->manifest().toMetadata().toUtf8()});
            for (int rank = 0; rank < ranks; ++rank) {
                std::vector<float> id0, coverage0, id1, coverage1;
                image->generateRankLayers(Image::Cryptomatte::CryptoLayer::Object, rank,
                                          id0, coverage0, id1, coverage1);
                const std::vector<float>* planes[4] = {&id0, &coverage0, &id1, &coverage1};
                for (int component = 0; component < 4; ++component) {
                    syntheticStorage.push_back(*planes[component]);
                    const int syntheticIndex =
                        static_cast<int>(syntheticStorage.size()) - 1;
                    channelNames.push_back(
                        QStringLiteral("%1%2.%3")
                            .arg(layerName)
                            .arg(rank, 2, 10, QLatin1Char('0'))
                            .arg(QLatin1String(kSuffixes[component])));
                    channelData.push_back(nullptr);
                    syntheticChannelIndices.push_back(syntheticIndex);
                }
            }
        };
    appendCryptomatteChannels(cryptomatteObject, QStringLiteral("CryptoObject"));
    appendCryptomatteChannels(cryptomatteMaterial, QStringLiteral("CryptoMaterial"));

    if (channelNames.empty()) {
        return makeError("validate", "Need at least one channel for multi-channel export.");
    }
    const int nch = static_cast<int>(channelNames.size());

    // Create ImageSpec with named channels
    const TypeDesc writeType = resolveWriteType(filePath, options);
    ImageSpec spec(width, height, nch, writeType);
    spec.channelnames.clear();
    for (int i = 0; i < nch; ++i) {
        spec.channelnames.push_back(channelNames[i].toUtf8().constData());
    }
    // Apply compression etc from options
    if (!options.compression.isEmpty()) {
        spec.attribute("compression", options.compression.toUtf8().constData());
    }
    if (options.compressionQuality >= 0) {
        spec.attribute("CompressionQuality", options.compressionQuality);
    }
    spec.set_colorspace(options.colorSpace.toUtf8().constData());
    QString iccError;
    if (!applyICCProfile(spec, options, &iccError)) {
        return makeError("encode.metadata", iccError);
    }
    applyStringAttributes(spec, options);
    // Specification Cryptomatte header attributes for every appended layer.
    // num_layers counts total rank layers across the appended types; readers
    // that scan attributes do not depend on it, but the standalone writer
    // emits the same field so combined files stay consistent.
    int cryptomatteRankTotal = 0;
    for (const auto& layer : cryptomatteAttributes) {
        cryptomatteRankTotal += layer.ranks;
        const QString metaPrefix =
            QStringLiteral("cryptomatte/%1/").arg(cryptomatteMetadataKey(layer.prefix));
        spec.attribute((metaPrefix + QStringLiteral("name")).toUtf8().constData(),
                       layer.prefix.toUtf8().constData());
        spec.attribute((metaPrefix + QStringLiteral("hash")).toUtf8().constData(),
                       "MurmurHash3_32");
        spec.attribute((metaPrefix + QStringLiteral("conversion")).toUtf8().constData(),
                       "uint32_to_float32");
        spec.attribute((metaPrefix + QStringLiteral("manifest")).toUtf8().constData(),
                       layer.manifest.constData());
    }
    if (!cryptomatteAttributes.empty()) {
        spec.attribute("cryptomatte/num_layers", cryptomatteRankTotal);
    }

    // Build interleaved pixel buffer
    std::vector<float> interleaved(pixelCount * nch, 0.0f);
    Parallel::ForPixels(0, height, width, height,
                  [&](int y) {
                      const std::size_t rowStart =
                          static_cast<std::size_t>(y) * width;
                      for (int x = 0; x < width; ++x) {
                          const std::size_t p = rowStart + x;
                          for (int c = 0; c < nch; ++c) {
                              if (channelData[c]) {
                                  const float value = channelData[c]->data()[p];
                                  interleaved[p * nch + c] = std::isfinite(value) ? value : 0.0f;
                                  continue;
                              }

                              const int syntheticIndex = syntheticChannelIndices[c];
                              if (syntheticIndex >= 0 &&
                                  syntheticIndex < static_cast<int>(syntheticStorage.size())) {
                                  const float value = syntheticStorage[syntheticIndex][p];
                                  interleaved[p * nch + c] = std::isfinite(value) ? value : 0.0f;
                              }
                          }
                      }
                  });

    // Do not route multi-channel data through encodeImageBufToPath(). That
    // helper intentionally writes display images (3/4 channels), whereas an
    // EXR may contain an arbitrary number of named channels. Asking OIIO to
    // read ROI::All() from such an ImageBuf after allocating only 4 channels
    // causes an out-of-bounds copy in ImageBuf::get_pixels().
    const QString tempPath = makeTemporaryPathNear(filePath);
    const QByteArray tempPathUtf8 = tempPath.toUtf8();
    std::unique_ptr<ImageOutput> out = ImageOutput::create(tempPathUtf8.constData());
    if (!out) {
        return makeError("encode.create",
                         "Could not create ImageOutput for: " + filePath);
    }
    if (!out->open(tempPathUtf8.constData(), spec)) {
        return makeError("encode.open",
                         "Could not open output: " +
                             QString::fromUtf8(out->geterror()));
    }
    // interleaved is float regardless of the destination storage type; OIIO
    // performs the conversion requested by spec.format while retaining every
    // named channel in the EXR.
    if (!out->write_image(TypeDesc::FLOAT, interleaved.data())) {
        const QString error = QString::fromUtf8(out->geterror());
        out->close();
        QFile::remove(tempPath);
        return makeError("encode.write", "Could not write image: " + error);
    }
    if (!out->close()) {
        QFile::remove(tempPath);
        return makeError("encode.close",
                         "Failed to close output: " +
                             QString::fromUtf8(out->geterror()));
    }

    ImageExportResult committed = commitAtomically(tempPath, filePath);
    if (!committed.success) {
        QFile::remove(tempPath);
        return committed;
    }
    return ImageExportResult{true, {}, {}};
}

std::future<ImageExportResult> ImageExporter::writeMultiChannelAsync(const MultiChannelImage& multiImage, const QString& filePath, const ImageExportOptions& options)
{
    auto promise = makeShared<std::promise<ImageExportResult>>();
    std::future<ImageExportResult> future = promise->get_future();
    auto imageCopy = makeShared<MultiChannelImage>(multiImage);

    std::thread([this, imageCopy, filePath, options, promise]() {
        ImageExportResult result = writeMultiChannel(*imageCopy, filePath, options);
        promise->set_value(result);
    }).detach();

    return future;
}

ImageExportResult ImageExporter::testWrite()
{
    return write(QImage(100, 100, QImage::Format_RGBA8888), "test_output.png", ImageExportOptions());
}

ImageExportResult ImageExporter::testWrite2()
{
    ImageExportResult result;
    result.success = true;
    return result;
}

}
