module;
#include <utility>
#include <future>
#include <memory>
#include <OpenImageIO/imagebuf.h>
#include "../../../include/Define/DllExportMacro.hpp"
#include <QObject>
#include <QImage>
#include <QString>
#include <wobjectdefs.h>

export module IO.ImageExporter;

import Image.ExportOptions;
import Image.MultiChannelImage;
import Image.ImageF32x4_RGBA;
import Image.Cryptomatte.Image;

export namespace ArtifactCore {

struct ImageExportResult {
    bool success = false;
    QString errorStage;
    QString errorMessage;
    operator bool() const { return success; }
};

/**
 * @brief Manage and export images with many formats.
 */
class LIBRARY_DLL_API ImageExporter : public QObject {
    W_OBJECT(ImageExporter)
public:
    explicit ImageExporter(QObject* parent = nullptr);
    ~ImageExporter();

    // Image export methods
    ImageExportResult write(const OIIO::ImageBuf& image, const QString& filePath, const ImageExportOptions& options);
    ImageExportResult write(const QImage& image, const QString& filePath, const ImageExportOptions& options);
    // Float RGBA export. Use this instead of write(QImage) whenever the caller
    // needs more than 8 bits: the QImage path quantizes to 8-bit before OIIO
    // ever sees the pixels, so 16/32-bit targets would only be labelled.
    ImageExportResult write(const ImageF32x4_RGBA& image, const QString& filePath, const ImageExportOptions& options);
    std::future<ImageExportResult> writeAsync(const OIIO::ImageBuf& image, const QString& filePath, const ImageExportOptions& options);
    std::future<ImageExportResult> writeAsync(const QImage& image, const QString& filePath, const ImageExportOptions& options);

    // Multi-channel (AOV) export: writes named channels to EXR / multi-channel formats.
    // When cryptomatteObject/cryptomatteMaterial are provided, specification-shaped
    // Cryptomatte rank channels and header attributes are appended to the same file;
    // the flat ObjectId/MaterialId AOV channels remain available independently.
    ImageExportResult writeMultiChannel(const MultiChannelImage& multiImage, const QString& filePath, const ImageExportOptions& options,
                                        const Image::Cryptomatte::CryptoImage* cryptomatteObject = nullptr,
                                        const Image::Cryptomatte::CryptoImage* cryptomatteMaterial = nullptr);
    std::future<ImageExportResult> writeMultiChannelAsync(const MultiChannelImage& multiImage, const QString& filePath, const ImageExportOptions& options);

    // Test methods (used in AppMain)
    ImageExportResult testWrite();
    ImageExportResult testWrite2();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}
