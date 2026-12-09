module;
#include <memory>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <numbers>
#include <unordered_map>
#include <utility>
#include <cstring>
#include <limits>

#define TINYOBJLOADER_IMPLEMENTATION
#include "ufbx.h"
#include <QDebug>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QHash>
#include <QByteArray>
#include <QMatrix3x3>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QRegularExpression>
#include <QString>
#include <QStringView>
#include <QTemporaryDir>
#include <QtEndian>
#include <QUrl>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <QVector>
#include <tinyobjloader/tiny_obj_loader.h>
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>
#undef TINYGLTF_NO_STB_IMAGE
#undef TINYGLTF_NO_STB_IMAGE_WRITE
#include <GLTFDocument.hpp>
#ifdef ARTIFACT_WITH_OPENUSD
// Qt defines `emit` as an empty keyword macro. OpenUSD includes oneTBB's
// profiling API, where `emit()` is a member function, so remove the macro
// after all Qt headers for this translation unit have been included.
#ifdef emit
#undef emit
#endif
#include <pxr/usd/sdf/assetPath.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/layerUtils.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/vt/array.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/property.h>
#include <pxr/usd/usd/primRange.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/mesh.h>
#include <pxr/usd/usdGeom/primvarsAPI.h>
#include <pxr/usd/usdGeom/xformCache.h>
#include <pxr/usd/usdShade/connectableAPI.h>
#include <pxr/usd/usdShade/material.h>
#include <pxr/usd/usdShade/materialBindingAPI.h>
#include <pxr/usd/usdShade/output.h>
#include <pxr/usd/usdShade/shader.h>
#include <pxr/usd/usdUtils/usdzPackage.h>
#endif

module MeshImporter;

import Mesh;
import Memory.SharedPtr;
import Utils.String.UniString;

namespace ArtifactCore {

class MeshImporter::Impl {
public:
  Impl() {}
  ~Impl() {
    if (cachedUfbxScene_) {
      ufbx_free_scene(cachedUfbxScene_);
      cachedUfbxScene_ = nullptr;
    }
    delete embeddedTextureDirectory_;
    embeddedTextureDirectory_ = nullptr;
  }
  MeshImporter::Backend lastBackend_ = MeshImporter::Backend::None;
  QString lastError_;
  QString lastBaseColorTexture_;
  QString lastMetallicRoughnessTexture_;
  QString lastNormalTexture_;
  QString lastEmissionTexture_;
  QString lastOcclusionTexture_;
  QString lastOpacityTexture_;
  QString lastClearcoatRoughnessTexture_;
  // PBR scalar factors (first ufbx material that specifies them).
  bool hasLastMetallicFactor_ = false;
  float lastMetallicFactor_ = 0.0f;
  bool hasLastRoughnessFactor_ = false;
  float lastRoughnessFactor_ = 0.5f;
  bool hasLastClearcoatFactor_ = false;
  float lastClearcoatFactor_ = 0.0f;
  bool hasLastClearcoatRoughnessFactor_ = false;
  float lastClearcoatRoughnessFactor_ = 0.03f;
  bool hasLastTransmissionFactor_ = false;
  float lastTransmissionFactor_ = 0.0f;
  bool hasLastIorFactor_ = false;
  float lastIorFactor_ = 1.5f;
  bool hasLastSheenFactor_ = false;
  float lastSheenFactor_ = 0.0f;
  bool hasLastSheenRoughnessFactor_ = false;
  float lastSheenRoughnessFactor_ = 0.5f;
  std::vector<MeshImporter::ImportedPbrMaterial> importedPbrMaterials_;
  std::vector<MeshImporter::ImportedCamera> importedCameras_;
  std::vector<MeshImporter::ImportedLight> importedLights_;
  QTemporaryDir* embeddedTextureDirectory_ = nullptr;

  // Per-source-mesh data produced by importers that concatenate several
  // primitives (USD stages).  Empty for the single-mesh import paths; the
  // lastXxx_ members above then describe the only source mesh.
  struct SourceMeshEntry {
    QString baseColorTexture;
    QString metallicRoughnessTexture;
    QString normalTexture;
    QString emissionTexture;
    QString occlusionTexture;
    QString opacityTexture;
    QString clearcoatRoughnessTexture;
    float metallic = 0.0f;
    float roughness = 0.5f;
    bool hasMetallic = false;
    bool hasRoughness = false;
    QMatrix4x4 transform;
  };
  QVector<SourceMeshEntry> sourceMeshes_;
  // Scratch buffers backing the const std::vector& accessors.  Keeping them on
  // the importer means a returned reference stays valid until the next call,
  // and one buffer per field type keeps two accessors of different types from
  // overwriting each other while the caller still holds the first result.
  mutable std::vector<MeshImporter::SourceMeshTransform> transformScratch_;
  mutable std::vector<UniString> baseColorTextureScratch_;
  mutable std::vector<UniString> metallicRoughnessTextureScratch_;
  mutable std::vector<UniString> normalTextureScratch_;
  mutable std::vector<UniString> emissionTextureScratch_;
  mutable std::vector<UniString> occlusionTextureScratch_;
  mutable std::vector<UniString> opacityTextureScratch_;
  mutable std::vector<UniString> clearcoatRoughnessTextureScratch_;
  mutable std::vector<float> metallicFactorScratch_;
  mutable std::vector<float> roughnessFactorScratch_;
  ufbx_scene* cachedUfbxScene_ = nullptr;
  QString cachedUfbxPath_;
#ifdef ARTIFACT_WITH_OPENUSD
  // Retained USD stage for identity export.  A stage is opened read-only and
  // kept alongside the path it was loaded from, so the original composition
  // can be written back out without rebuilding it from the flattened Mesh.
  // Reset together with the mesh so a reload cannot pair a stale stage with a
  // freshly imported one.
  pxr::UsdStageRefPtr cachedUsdStage_;
  QString cachedUsdPath_;
#endif
  QVector<QMatrix4x4> skinPoseScratch_;

  static constexpr int kPointCloudBudget = 262144;

  // Spatially uniform voxel decimation for vertex-only point clouds.
  // Keeps the first point per cell; the cell starts sized for the budget
  // and is refined while the budget is under-utilized. Deterministic for a
  // given input order. Colors are reordered only when they match the
  // positions one-to-one.
  static void decimatePointCloud(QVector<QVector3D>& positions,
                                 QVector<QVector4D>& colors, int budget) {
    const int count = positions.size();
    if (count <= budget || budget <= 0) return;
    QVector3D minB(std::numeric_limits<float>::max(),
                   std::numeric_limits<float>::max(),
                   std::numeric_limits<float>::max());
    QVector3D maxB(std::numeric_limits<float>::lowest(),
                   std::numeric_limits<float>::lowest(),
                   std::numeric_limits<float>::lowest());
    for (const QVector3D& p : positions) {
      minB.setX(std::min(minB.x(), p.x()));
      minB.setY(std::min(minB.y(), p.y()));
      minB.setZ(std::min(minB.z(), p.z()));
      maxB.setX(std::max(maxB.x(), p.x()));
      maxB.setY(std::max(maxB.y(), p.y()));
      maxB.setZ(std::max(maxB.z(), p.z()));
    }
    const double ex = std::max(0.0, static_cast<double>(maxB.x() - minB.x()));
    const double ey = std::max(0.0, static_cast<double>(maxB.y() - minB.y()));
    const double ez = std::max(0.0, static_cast<double>(maxB.z() - minB.z()));
    const double maxExtent = std::max(ex, std::max(ey, ez));
    double cell = 1.0;
    const double volume = ex * ey * ez;
    if (volume > 0.0) {
      cell = std::cbrt(volume / static_cast<double>(budget));
    } else if (maxExtent > 0.0) {
      cell = maxExtent / std::cbrt(static_cast<double>(budget));
    }
    if (!(cell > 0.0)) cell = 1.0;
    const bool reorderColors = colors.size() == count;
    QVector<int> kept;
    kept.reserve(budget);
    for (int iter = 0; iter < 8; ++iter) {
      std::unordered_map<std::int64_t, std::uint32_t> seen;
      seen.reserve(static_cast<size_t>(budget) * 2);
      kept.clear();
      const double invCell = 1.0 / cell;
      for (int i = 0; i < count; ++i) {
        const QVector3D& p = positions[i];
        const int ix = static_cast<int>(std::clamp(std::floor((p.x() - minB.x()) * invCell), -2.0e9, 2.0e9));
        const int iy = static_cast<int>(std::clamp(std::floor((p.y() - minB.y()) * invCell), -2.0e9, 2.0e9));
        const int iz = static_cast<int>(std::clamp(std::floor((p.z() - minB.z()) * invCell), -2.0e9, 2.0e9));
        std::uint64_t key = 1469598103934665603ull;
        key ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) + 0x9e3779b9ull + (key << 6) + (key >> 2);
        key ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(iy)) + 0x9e3779b9ull + (key << 6) + (key >> 2);
        key ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(iz)) + 0x9e3779b9ull + (key << 6) + (key >> 2);
        if (seen.emplace(static_cast<std::int64_t>(key), static_cast<std::uint32_t>(i)).second) {
          kept.push_back(i);
          if (kept.size() >= budget) break;
        }
      }
      if (kept.size() >= budget || kept.size() >= count || cell <= 1.0e-9) break;
      // Under-utilized budget (clustered input): refine and retry.
      cell *= 0.5;
    }
    if (kept.size() >= count) return;
    QVector<QVector3D> decimatedPositions;
    decimatedPositions.reserve(kept.size());
    QVector<QVector4D> decimatedColors;
    if (reorderColors) decimatedColors.reserve(kept.size());
    for (const int index : kept) {
      decimatedPositions.push_back(positions[index]);
      if (reorderColors) decimatedColors.push_back(colors[index]);
    }
    positions = decimatedPositions;
    if (reorderColors) colors = decimatedColors;
  }

  static QString ufbxStringToQString(const ufbx_string& s)
  {
    if (!s.data || s.length == 0) {
      return {};
    }
    return QString::fromUtf8(s.data, static_cast<int>(s.length));
  }

  static QString resolveTexturePath(const QString& modelPath,
                                   const QString& texturePath)
  {
    if (texturePath.isEmpty()) {
      return {};
    }
    const QFileInfo texInfo(texturePath);
    if (texInfo.isAbsolute()) {
      return QDir::cleanPath(texInfo.absoluteFilePath());
    }
    const QFileInfo modelInfo(modelPath);
    return QDir(modelInfo.absolutePath()).absoluteFilePath(texturePath);
  }

  void setLastBaseColorTexture(const QString& path)
  {
    lastBaseColorTexture_ = QDir::cleanPath(path.trimmed());
  }

  void setLastMetallicRoughnessTexture(const QString& path)
  {
    lastMetallicRoughnessTexture_ = QDir::cleanPath(path.trimmed());
  }

  void setLastNormalTexture(const QString& path)
  {
    lastNormalTexture_ = QDir::cleanPath(path.trimmed());
  }

  void setLastEmissionTexture(const QString& path)
  {
    lastEmissionTexture_ = QDir::cleanPath(path.trimmed());
  }

  void setLastOcclusionTexture(const QString& path)
  {
    lastOcclusionTexture_ = QDir::cleanPath(path.trimmed());
  }

  void setLastOpacityTexture(const QString& path)
  {
    lastOpacityTexture_ = QDir::cleanPath(path.trimmed());
  }

  void detectTexturesFromUfbx(const QString& modelPath, ufbx_scene* scene)
  {
    if (!scene) {
      return;
    }
    const bool normalizeFbxUvOrigin = modelPath.endsWith(
        QStringLiteral(".fbx"), Qt::CaseInsensitive);

    for (size_t i = 0; i < scene->materials.count; ++i) {
      const ufbx_material* material = scene->materials[i];
      if (!material) {
        importedPbrMaterials_.emplace_back();
        continue;
      }

      MeshImporter::ImportedPbrMaterial imported;
      imported.name = UniString::fromQString(
          ufbxStringToQString(material->name));

      const auto texturePath = [&](const ufbx_texture* texture) {
        if (!texture || texture->type != UFBX_TEXTURE_FILE) return QString();
        const QString absoluteFilename =
            ufbxStringToQString(texture->absolute_filename);
        const QString relativeFilename =
            ufbxStringToQString(texture->relative_filename);
        const QString filename = ufbxStringToQString(texture->filename);
        QString unresolvedPath;
        const auto tryCandidate = [&](const QString& candidate) {
          if (candidate.isEmpty()) return QString();
          const QString resolved = resolveTexturePath(modelPath, candidate);
          if (unresolvedPath.isEmpty()) unresolvedPath = resolved;
          return QFileInfo(resolved).isFile() ? resolved : QString();
        };
        QString resolved = tryCandidate(absoluteFilename);
        if (resolved.isEmpty()) resolved = tryCandidate(relativeFilename);
        if (resolved.isEmpty()) resolved = tryCandidate(filename);

        // Exported FBX files often retain an absolute path from the authoring
        // machine while the delivered image sits in a nearby Textures folder.
        // Search a bounded number of adjacent asset folders without an
        // unbounded recursive scan or ambiguous project-wide basename match.
        if (resolved.isEmpty()) {
          QString textureBasename = QFileInfo(filename).fileName();
          if (textureBasename.isEmpty()) {
            textureBasename = QFileInfo(relativeFilename).fileName();
          }
          if (textureBasename.isEmpty()) {
            textureBasename = QFileInfo(absoluteFilename).fileName();
          }
          if (!textureBasename.isEmpty()) {
            QString textureSubdirectory = QFileInfo(absoluteFilename)
                                             .dir().dirName();
            if (textureSubdirectory.isEmpty() ||
                textureSubdirectory == QStringLiteral(".")) {
              textureSubdirectory = QFileInfo(relativeFilename)
                                        .dir().dirName();
            }
            if (textureSubdirectory == QStringLiteral(".")) {
              textureSubdirectory.clear();
            }
            QDir searchDirectory(QFileInfo(modelPath).absolutePath());
            for (int depth = 0; depth < 4 && resolved.isEmpty(); ++depth) {
              const QString directPath =
                  searchDirectory.filePath(textureBasename);
              if (QFileInfo(directPath).isFile()) {
                resolved = QDir::cleanPath(directPath);
                break;
              }
              for (const QString& folder : {QStringLiteral("Textures"),
                                            QStringLiteral("textures"),
                                            QStringLiteral("Texture"),
                                            QStringLiteral("texture")}) {
                QString textureDirectory =
                    searchDirectory.filePath(folder);
                if (!textureSubdirectory.isEmpty()) {
                  textureDirectory = QDir(textureDirectory).filePath(
                      textureSubdirectory);
                }
                const QString nearbyPath =
                    QDir(textureDirectory).filePath(textureBasename);
                if (QFileInfo(nearbyPath).isFile()) {
                  resolved = QDir::cleanPath(nearbyPath);
                  break;
                }
              }
              if (resolved.isEmpty() && !searchDirectory.cdUp()) break;
            }
          }
        }
        if (!resolved.isEmpty()) return resolved;

        ufbx_blob embedded = texture->content;
        if ((!embedded.data || embedded.size == 0) && texture->has_file &&
            texture->file_index < scene->texture_files.count) {
          embedded = scene->texture_files[texture->file_index].content;
        }
        if (!embedded.data || embedded.size == 0 ||
            embedded.size > static_cast<size_t>(std::numeric_limits<qint64>::max())) {
          return unresolvedPath;
        }
        if (!embeddedTextureDirectory_) {
          embeddedTextureDirectory_ = new QTemporaryDir(
              QDir::tempPath() + QStringLiteral("/ArtifactFbxTextures-XXXXXX"));
          if (!embeddedTextureDirectory_->isValid()) {
            delete embeddedTextureDirectory_;
            embeddedTextureDirectory_ = nullptr;
            return unresolvedPath;
          }
        }
        QString suffixSource = filename;
        if (suffixSource.isEmpty()) suffixSource = relativeFilename;
        if (suffixSource.isEmpty()) suffixSource = absoluteFilename;
        QString suffix = QFileInfo(suffixSource).suffix().toLower();
        if (suffix != QStringLiteral("png") &&
            suffix != QStringLiteral("jpg") &&
            suffix != QStringLiteral("jpeg") &&
            suffix != QStringLiteral("tga") &&
            suffix != QStringLiteral("bmp")) {
          suffix = QStringLiteral("bin");
        }
        const QString embeddedPath = embeddedTextureDirectory_->filePath(
            QStringLiteral("%1.%2").arg(texture->element_id).arg(suffix));
        if (!QFileInfo::exists(embeddedPath)) {
          QFile output(embeddedPath);
          if (!output.open(QIODevice::WriteOnly) ||
              output.write(static_cast<const char*>(embedded.data),
                           static_cast<qint64>(embedded.size)) !=
                  static_cast<qint64>(embedded.size)) {
            return unresolvedPath;
          }
        }
        return embeddedPath;
      };
      const auto assignTexture = [&](const ufbx_texture* texture, auto&& setter,
                                     const char* label) {
        const QString resolved = texturePath(texture);
        if (resolved.isEmpty()) return;
        setter(resolved);
        qDebug() << "[MeshImporter] ufbx" << label << ":" << resolved;
      };
      const auto setImportedTexture = [&](const ufbx_texture* texture,
                                          UniString* destination) {
        const QString resolved = texturePath(texture);
        if (!resolved.isEmpty()) {
          *destination = UniString::fromQString(resolved);
        }
      };
      const auto preferredPbrTexture = [](const ufbx_material_map& pbrMap,
                                          const ufbx_material_map& fbxMap) {
        return pbrMap.texture ? pbrMap.texture : fbxMap.texture;
      };
      const auto captureUvTransform = [&](const ufbx_texture* texture,
          MeshImporter::ImportedPbrTextureTransform* destination) {
        if (!texture) return;
        if (texture->has_uv_transform) {
          destination->scaleU = static_cast<float>(texture->uv_transform.scale.x);
          destination->scaleV = static_cast<float>(texture->uv_transform.scale.y);
          destination->offsetU = static_cast<float>(texture->uv_transform.translation.x);
          destination->offsetV = static_cast<float>(texture->uv_transform.translation.y);
          const ufbx_vec3 euler = ufbx_quat_to_euler(
              texture->uv_transform.rotation, UFBX_ROTATION_ORDER_XYZ);
          destination->rotationDegrees = static_cast<float>(euler.z);
          destination->hasTransform = true;
          if (normalizeFbxUvOrigin) {
            // Imported FBX mesh UVs use image-row (top-left) coordinates.
            // Conjugate the source transform by F(u,v)=(u,1-v), so the
            // texture transform keeps the same placement after that change.
            const double radians = euler.z * std::numbers::pi / 180.0;
            destination->offsetU -= destination->scaleV * std::sin(radians);
            destination->offsetV = 1.0f - destination->offsetV -
                destination->scaleV * std::cos(radians);
            destination->rotationDegrees = -destination->rotationDegrees;
          }
        }
        const QString uvName = ufbxStringToQString(texture->uv_set);
        if (uvName.isEmpty()) return;
        for (size_t meshIndex = 0; meshIndex < scene->meshes.count; ++meshIndex) {
          const ufbx_mesh* sourceMesh = scene->meshes[meshIndex];
          if (!sourceMesh) continue;
          for (size_t uvIndex = 0; uvIndex < sourceMesh->uv_sets.count; ++uvIndex) {
            if (ufbxStringToQString(sourceMesh->uv_sets[uvIndex].name) == uvName) {
              destination->uvSet = uvIndex == 1 ? 1 : 0;
              return;
            }
          }
        }
      };
      const auto captureMaterialScalar = [](
          const ufbx_material_map& map, float minimum, float maximum,
          float fallback, float* value, bool* hasValue) {
        if (!map.has_value || !std::isfinite(map.value_real)) return;
        const float converted = static_cast<float>(map.value_real);
        *value = std::isfinite(converted)
            ? std::clamp(converted, minimum, maximum) : fallback;
        *hasValue = std::isfinite(converted);
      };
      const auto linearToSrgb = [](float value) {
        value = std::clamp(value, 0.0f, 1.0f);
        return value <= 0.0031308f
            ? value * 12.92f
            : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
      };
      // pbr.base_factor carries the scalar weight of the diffuse/base color
      // (FBX DiffuseFactor, 3ds Max and OpenPBR base_weight). glTF's
      // baseColorFactor is already folded into pbr.base_color, so the map is
      // absent there. The weight belongs to linear space, hence the multiply
      // happens before the sRGB encode instead of scaling the encoded color.
      float baseColorWeight = 1.0f;
      if (material->pbr.base_factor.has_value &&
          std::isfinite(material->pbr.base_factor.value_real)) {
        baseColorWeight = std::clamp(
            static_cast<float>(material->pbr.base_factor.value_real),
            0.0f, 1.0f);
        imported.baseColorFactor = baseColorWeight;
        imported.hasBaseColorFactor = true;
      }
      if (material->pbr.base_color.has_value &&
          material->pbr.base_color.value_components >= 3) {
        imported.baseColor[0] = linearToSrgb(
            static_cast<float>(material->pbr.base_color.value_vec4.x) *
            baseColorWeight);
        imported.baseColor[1] = linearToSrgb(
            static_cast<float>(material->pbr.base_color.value_vec4.y) *
            baseColorWeight);
        imported.baseColor[2] = linearToSrgb(
            static_cast<float>(material->pbr.base_color.value_vec4.z) *
            baseColorWeight);
        imported.baseColor[3] = std::clamp(static_cast<float>(
            material->pbr.base_color.value_vec4.w), 0.0f, 1.0f);
        imported.hasBaseColor = true;
      }
      captureMaterialScalar(material->pbr.metalness, 0.0f, 1.0f, 0.0f,
                            &imported.metallic, &imported.hasMetallic);
      captureMaterialScalar(material->pbr.roughness, 0.0f, 1.0f, 0.5f,
                            &imported.roughness, &imported.hasRoughness);
      captureMaterialScalar(material->pbr.diffuse_roughness, 0.0f, 1.0f,
                            0.0f, &imported.diffuseRoughness,
                            &imported.hasDiffuseRoughness);
      captureMaterialScalar(material->pbr.coat_factor, 0.0f, 1.0f, 0.0f,
                            &imported.clearcoat, &imported.hasClearcoat);
      captureMaterialScalar(material->pbr.coat_roughness, 0.0f, 1.0f,
                            0.03f, &imported.clearcoatRoughness,
                            &imported.hasClearcoatRoughness);
      captureMaterialScalar(material->pbr.coat_ior, 1.0f, 2.0f, 1.5f,
                            &imported.clearcoatIor,
                            &imported.hasClearcoatIor);
      captureMaterialScalar(material->pbr.thin_film_thickness,
                            0.0f, 1000.0f, 0.0f,
                            &imported.thinFilmThickness,
                            &imported.hasThinFilmThickness);
      captureMaterialScalar(material->pbr.thin_film_ior, 1.0f, 2.5f, 1.33f,
                            &imported.thinFilmIor,
                            &imported.hasThinFilmIor);
      captureMaterialScalar(material->pbr.opacity, 0.0f, 1.0f, 1.0f,
                            &imported.opacity, &imported.hasOpacity);
      captureMaterialScalar(material->pbr.emission_factor, 0.0f, 100000.0f,
                            0.0f, &imported.emissionStrength,
                            &imported.hasEmissionStrength);
      captureMaterialScalar(material->pbr.transmission_factor, 0.0f, 1.0f,
                            0.0f, &imported.transmission,
                            &imported.hasTransmission);
      captureMaterialScalar(material->pbr.specular_ior, 1.0f, 3.0f, 1.5f,
                            &imported.ior, &imported.hasIor);
      captureMaterialScalar(material->pbr.sheen_factor, 0.0f, 1.0f, 0.0f,
                            &imported.sheen, &imported.hasSheen);
      captureMaterialScalar(material->pbr.sheen_roughness, 0.0f, 1.0f,
                            0.5f, &imported.sheenRoughness,
                            &imported.hasSheenRoughness);
      captureMaterialScalar(material->pbr.subsurface_factor, 0.0f, 1.0f,
                            0.0f, &imported.subsurface,
                            &imported.hasSubsurface);
      captureMaterialScalar(material->pbr.subsurface_anisotropy,
                            -0.9f, 0.9f, 0.0f,
                            &imported.subsurfaceAnisotropy,
                            &imported.hasSubsurfaceAnisotropy);
      captureMaterialScalar(material->pbr.specular_anisotropy,
                            -1.0f, 1.0f, 0.0f, &imported.anisotropy,
                            &imported.hasAnisotropy);
      if (material->pbr.specular_factor.has_value) {
        float sourceFactor = 1.0f;
        bool hasFactor = false;
        captureMaterialScalar(material->pbr.specular_factor, 0.0f, 1.0f,
                              1.0f, &sourceFactor, &hasFactor);
        if (hasFactor) {
          imported.specular = sourceFactor * 0.5f;
          imported.hasSpecular = true;
        }
      }
      if (material->pbr.specular_color.has_value &&
          material->pbr.specular_color.value_components >= 3) {
        imported.specularTint[0] = linearToSrgb(
            static_cast<float>(material->pbr.specular_color.value_vec3.x));
        imported.specularTint[1] = linearToSrgb(
            static_cast<float>(material->pbr.specular_color.value_vec3.y));
        imported.specularTint[2] = linearToSrgb(
            static_cast<float>(material->pbr.specular_color.value_vec3.z));
        imported.hasSpecularTint = true;
      }
      if (material->pbr.sheen_color.has_value &&
          material->pbr.sheen_color.value_components >= 3) {
        imported.sheenTint[0] = linearToSrgb(
            static_cast<float>(material->pbr.sheen_color.value_vec3.x));
        imported.sheenTint[1] = linearToSrgb(
            static_cast<float>(material->pbr.sheen_color.value_vec3.y));
        imported.sheenTint[2] = linearToSrgb(
            static_cast<float>(material->pbr.sheen_color.value_vec3.z));
        imported.hasSheenTint = true;
      }
      if (material->pbr.coat_color.has_value &&
          material->pbr.coat_color.value_components >= 3) {
        imported.clearcoatTint[0] = linearToSrgb(
            static_cast<float>(material->pbr.coat_color.value_vec3.x));
        imported.clearcoatTint[1] = linearToSrgb(
            static_cast<float>(material->pbr.coat_color.value_vec3.y));
        imported.clearcoatTint[2] = linearToSrgb(
            static_cast<float>(material->pbr.coat_color.value_vec3.z));
        imported.hasClearcoatTint = true;
      }
      if (material->pbr.emission_color.has_value &&
          material->pbr.emission_color.value_components >= 3) {
        imported.emissionColor[0] = linearToSrgb(
            static_cast<float>(material->pbr.emission_color.value_vec3.x));
        imported.emissionColor[1] = linearToSrgb(
            static_cast<float>(material->pbr.emission_color.value_vec3.y));
        imported.emissionColor[2] = linearToSrgb(
            static_cast<float>(material->pbr.emission_color.value_vec3.z));
        imported.hasEmissionColor = true;
      }
      if (material->pbr.subsurface_color.has_value &&
          material->pbr.subsurface_color.value_components >= 3) {
        imported.subsurfaceColor[0] = linearToSrgb(
            static_cast<float>(material->pbr.subsurface_color.value_vec3.x));
        imported.subsurfaceColor[1] = linearToSrgb(
            static_cast<float>(material->pbr.subsurface_color.value_vec3.y));
        imported.subsurfaceColor[2] = linearToSrgb(
            static_cast<float>(material->pbr.subsurface_color.value_vec3.z));
        imported.hasSubsurfaceColor = true;
      }
      if (material->pbr.subsurface_radius.has_value &&
          material->pbr.subsurface_radius.value_components >= 3) {
        imported.subsurfaceRadius[0] = std::clamp(static_cast<float>(
            material->pbr.subsurface_radius.value_vec3.x), 0.0f, 10.0f);
        imported.subsurfaceRadius[1] = std::clamp(static_cast<float>(
            material->pbr.subsurface_radius.value_vec3.y), 0.0f, 10.0f);
        imported.subsurfaceRadius[2] = std::clamp(static_cast<float>(
            material->pbr.subsurface_radius.value_vec3.z), 0.0f, 10.0f);
        imported.hasSubsurfaceRadius = true;
      }
      const ufbx_texture* baseColorTexture = preferredPbrTexture(
          material->pbr.base_color, material->fbx.diffuse_color);
      const ufbx_texture* normalTexture = preferredPbrTexture(
          material->pbr.normal_map, material->fbx.normal_map);
      setImportedTexture(baseColorTexture,
                         &imported.baseColorTexture);
      // base_factor is the diffuse/base weight, never a packed B/G MR map.
      // Explicit PBR shaders provide independent scalar maps instead.
      if (material->features.pbr.enabled) {
        setImportedTexture(material->pbr.metalness.texture, &imported.metallicTexture);
        setImportedTexture(material->pbr.roughness.texture, &imported.roughnessTexture);
        captureUvTransform(material->pbr.metalness.texture, &imported.metallicUv);
        captureUvTransform(material->pbr.roughness.texture, &imported.roughnessUv);
      }
      setImportedTexture(normalTexture,
                         &imported.normalTexture);
      setImportedTexture(material->pbr.coat_factor.texture,
                         &imported.clearcoatTexture);
      setImportedTexture(material->pbr.coat_roughness.texture,
                         &imported.clearcoatRoughnessTexture);
      setImportedTexture(material->pbr.coat_normal.texture,
                         &imported.clearcoatNormalTexture);
      setImportedTexture(material->pbr.emission_color.texture,
                         &imported.emissionTexture);
      setImportedTexture(material->pbr.ambient_occlusion.texture,
                         &imported.occlusionTexture);
      setImportedTexture(material->pbr.opacity.texture,
                         &imported.opacityTexture);
      setImportedTexture(material->pbr.sheen_color.texture,
                         &imported.sheenColorTexture);
      setImportedTexture(material->pbr.sheen_roughness.texture,
                         &imported.sheenRoughnessTexture);
      setImportedTexture(material->pbr.specular_anisotropy.texture,
                         &imported.anisotropyTexture);
      captureUvTransform(baseColorTexture, &imported.baseColorUv);
      captureUvTransform(normalTexture, &imported.normalUv);
      captureUvTransform(material->pbr.coat_factor.texture,
                         &imported.clearcoatUv);
      captureUvTransform(material->pbr.coat_roughness.texture,
                         &imported.clearcoatRoughnessUv);
      captureUvTransform(material->pbr.coat_normal.texture,
                         &imported.clearcoatNormalUv);
      captureUvTransform(material->pbr.emission_color.texture,
                         &imported.emissionUv);
      captureUvTransform(material->pbr.ambient_occlusion.texture,
                         &imported.occlusionUv);
      captureUvTransform(material->pbr.opacity.texture, &imported.opacityUv);
      captureUvTransform(material->pbr.sheen_color.texture,
                         &imported.sheenColorUv);
      captureUvTransform(material->pbr.sheen_roughness.texture,
                         &imported.sheenRoughnessUv);
      captureUvTransform(material->pbr.specular_anisotropy.texture,
                         &imported.anisotropyUv);
      importedPbrMaterials_.push_back(std::move(imported));

      assignTexture(baseColorTexture, [&](const QString& p) { setLastBaseColorTexture(p); }, "base color texture");
      // PBR scalar factors: first material wins. has_value guards files that
      // leave the factor unspecified (ufbx fills defaults otherwise).
      if (!hasLastMetallicFactor_ && material->pbr.metalness.has_value) {
        const double v = material->pbr.metalness.value_real;
        if (std::isfinite(v)) {
          lastMetallicFactor_ = std::clamp(static_cast<float>(v), 0.0f, 1.0f);
          hasLastMetallicFactor_ = true;
        }
      }
      if (!hasLastRoughnessFactor_ && material->pbr.roughness.has_value) {
        const double v = material->pbr.roughness.value_real;
        if (std::isfinite(v)) {
          lastRoughnessFactor_ = std::clamp(static_cast<float>(v), 0.0f, 1.0f);
          hasLastRoughnessFactor_ = true;
        }
      }
      const auto captureScalar = [](const ufbx_material_map& map,
                                    bool* hasValue, float* output,
                                    float minimum, float maximum,
                                    float fallback) {
        if (*hasValue || !map.has_value || !std::isfinite(map.value_real)) {
          return;
        }
        *output = std::clamp(static_cast<float>(map.value_real), minimum,
                             maximum);
        if (!std::isfinite(*output)) {
          *output = fallback;
          return;
        }
        *hasValue = true;
      };
      captureScalar(material->pbr.coat_factor, &hasLastClearcoatFactor_,
                    &lastClearcoatFactor_, 0.0f, 1.0f, 0.0f);
      captureScalar(material->pbr.coat_roughness,
                    &hasLastClearcoatRoughnessFactor_,
                    &lastClearcoatRoughnessFactor_, 0.0f, 1.0f, 0.03f);
      captureScalar(material->pbr.transmission_factor,
                    &hasLastTransmissionFactor_, &lastTransmissionFactor_,
                    0.0f, 1.0f, 0.0f);
      captureScalar(material->pbr.specular_ior, &hasLastIorFactor_,
                    &lastIorFactor_, 1.0f, 3.0f, 1.5f);
      captureScalar(material->pbr.sheen_factor, &hasLastSheenFactor_,
                    &lastSheenFactor_, 0.0f, 1.0f, 0.0f);
      captureScalar(material->pbr.sheen_roughness,
                    &hasLastSheenRoughnessFactor_,
                    &lastSheenRoughnessFactor_, 0.0f, 1.0f, 0.5f);
      if (lastNormalTexture_.isEmpty()) {
        assignTexture(normalTexture, [&](const QString& p) { setLastNormalTexture(p); }, "normal texture");
      }
      if (lastEmissionTexture_.isEmpty()) {
        assignTexture(material->pbr.emission_color.texture, [&](const QString& p) { setLastEmissionTexture(p); }, "emission texture");
      }
      if (lastOpacityTexture_.isEmpty()) {
        assignTexture(material->pbr.opacity.texture, [&](const QString& p) { setLastOpacityTexture(p); }, "opacity texture");
      }
      if (lastOcclusionTexture_.isEmpty()) {
        assignTexture(material->pbr.ambient_occlusion.texture, [&](const QString& p) { setLastOcclusionTexture(p); }, "occlusion texture");
      }

    }
  }

  void detectGltfAnisotropy(const QString& modelPath)
  {
    const bool isGlb = modelPath.endsWith(QStringLiteral(".glb"),
                                          Qt::CaseInsensitive);
    if (!isGlb && !modelPath.endsWith(QStringLiteral(".gltf"),
                                      Qt::CaseInsensitive)) {
      return;
    }
    QFile file(modelPath);
    if (!file.open(QIODevice::ReadOnly)) {
      return;
    }
    QByteArray jsonData = file.readAll();
    if (isGlb) {
      const auto readU32 = [&jsonData](qsizetype offset) -> quint32 {
        return qFromLittleEndian<quint32>(
            reinterpret_cast<const uchar*>(jsonData.constData() + offset));
      };
      constexpr quint32 glbMagic = 0x46546c67u;
      constexpr quint32 jsonChunkType = 0x4e4f534au;
      if (jsonData.size() < 20 || readU32(0) != glbMagic ||
          readU32(4) != 2u || readU32(8) >
              static_cast<quint32>(jsonData.size()) || readU32(8) < 20u) {
        return;
      }
      const qsizetype declaredLength = static_cast<qsizetype>(readU32(8));
      qsizetype chunkOffset = 12;
      QByteArray extractedJson;
      while (chunkOffset <= declaredLength - 8) {
        const quint32 chunkLength = readU32(chunkOffset);
        const quint32 chunkType = readU32(chunkOffset + 4);
        const qsizetype chunkDataOffset = chunkOffset + 8;
        if (static_cast<qsizetype>(chunkLength) >
            declaredLength - chunkDataOffset) {
          return;
        }
        if (chunkType == jsonChunkType) {
          extractedJson = jsonData.mid(chunkDataOffset,
                                       static_cast<qsizetype>(chunkLength));
          break;
        }
        chunkOffset = chunkDataOffset + static_cast<qsizetype>(chunkLength);
      }
      if (extractedJson.isEmpty()) return;
      jsonData = std::move(extractedJson);
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(jsonData,
                                                            &parseError);
    if (parseError.error != QJsonParseError::NoError ||
        !document.isObject()) {
      return;
    }
    const QJsonObject root = document.object();
    const QJsonArray materials = root.value(QStringLiteral("materials"))
                                     .toArray();
    const QJsonArray textures = root.value(QStringLiteral("textures"))
                                    .toArray();
    const QJsonArray images = root.value(QStringLiteral("images"))
                                  .toArray();
    const float radiansToDegrees = 180.0f / std::numbers::pi_v<float>;
    const auto readPair = [](const QJsonValue& value, float* first,
                             float* second) {
      if (!value.isArray()) return false;
      const QJsonArray array = value.toArray();
      if (array.size() < 2 || !array[0].isDouble() ||
          !array[1].isDouble()) return false;
      const double x = array[0].toDouble();
      const double y = array[1].toDouble();
      if (!std::isfinite(x) || !std::isfinite(y)) return false;
      *first = static_cast<float>(x);
      *second = static_cast<float>(y);
      return true;
    };

    const size_t materialCount = std::min(
        static_cast<size_t>(materials.size()), importedPbrMaterials_.size());
    for (size_t materialIndex = 0; materialIndex < materialCount;
         ++materialIndex) {
      const QJsonObject material = materials[static_cast<qsizetype>(materialIndex)]
                                       .toObject();
      qsizetype importedIndex = static_cast<qsizetype>(materialIndex);
      const QString materialName = material.value(
          QStringLiteral("name")).toString();
      if (!materialName.isEmpty() &&
          importedPbrMaterials_[importedIndex].name.toQString() != materialName) {
        qsizetype matchingIndex = -1;
        bool ambiguousName = false;
        for (qsizetype candidate = 0;
             candidate < static_cast<qsizetype>(importedPbrMaterials_.size());
             ++candidate) {
          if (importedPbrMaterials_[candidate].name.toQString() == materialName) {
            if (matchingIndex >= 0) {
              ambiguousName = true;
              break;
            }
            matchingIndex = candidate;
          }
        }
        if (matchingIndex >= 0 && !ambiguousName) {
          importedIndex = matchingIndex;
        }
      }
      const QJsonObject extensions =
          material.value(QStringLiteral("extensions")).toObject();
      const QJsonObject anisotropy = extensions.value(
          QStringLiteral("KHR_materials_anisotropy")).toObject();
      if (anisotropy.isEmpty()) continue;

      auto& imported = importedPbrMaterials_[importedIndex];
      const double strength = anisotropy.value(
          QStringLiteral("anisotropyStrength")).toDouble(0.0);
      const double rotation = anisotropy.value(
          QStringLiteral("anisotropyRotation")).toDouble(0.0);
      if (std::isfinite(strength)) {
        imported.anisotropy = std::clamp(static_cast<float>(strength),
                                         0.0f, 1.0f);
        imported.hasAnisotropy = true;
      }
      if (std::isfinite(rotation)) {
        const double normalizedRotation = std::remainder(
            rotation, 2.0 * std::numbers::pi_v<double>);
        imported.anisotropyRotationDegrees =
            static_cast<float>(normalizedRotation * radiansToDegrees);
        imported.hasAnisotropyRotation = true;
      }

      const QJsonObject textureInfo = anisotropy.value(
          QStringLiteral("anisotropyTexture")).toObject();
      const int textureIndex = textureInfo.value(
          QStringLiteral("index")).toInt(-1);
      if (textureIndex < 0 || textureIndex >= textures.size()) continue;
      const QJsonObject texture = textures[textureIndex].toObject();
      const int imageIndex = texture.value(QStringLiteral("source")).toInt(-1);
      if (imageIndex < 0 || imageIndex >= images.size()) continue;
      const QString uri = images[imageIndex].toObject().value(
          QStringLiteral("uri")).toString();
      if (uri.isEmpty() || uri.startsWith(QStringLiteral("data:"),
                                            Qt::CaseInsensitive) ||
          uri.contains(QStringLiteral("://"))) {
        continue;
      }
      const QString imagePath = resolveTexturePath(
          modelPath, QUrl::fromPercentEncoding(uri.toUtf8()));
      if (imagePath.isEmpty() || !QFileInfo(imagePath).isFile()) continue;
      imported.anisotropyTexture = UniString::fromQString(imagePath);

      auto& uv = imported.anisotropyUv;
      uv.uvSet = std::clamp(textureInfo.value(
          QStringLiteral("texCoord")).toInt(0), 0, 1);
      uv.hasTransform = textureInfo.contains(QStringLiteral("texCoord"));
      const QJsonObject textureExtensions = textureInfo.value(
          QStringLiteral("extensions")).toObject();
      const QJsonObject textureTransform = textureExtensions.value(
          QStringLiteral("KHR_texture_transform")).toObject();
      if (!textureTransform.isEmpty()) {
        float gltfOffsetU = 0.0f;
        float gltfOffsetV = 0.0f;
        float scaleU = 1.0f;
        float scaleV = 1.0f;
        const bool hasOffset = readPair(textureTransform.value(
            QStringLiteral("offset")), &gltfOffsetU, &gltfOffsetV);
        const bool hasScale = readPair(textureTransform.value(
            QStringLiteral("scale")), &scaleU, &scaleV);
        gltfOffsetU = std::clamp(gltfOffsetU, -1000000.0f, 1000000.0f);
        gltfOffsetV = std::clamp(gltfOffsetV, -1000000.0f, 1000000.0f);
        scaleU = std::clamp(scaleU, 0.0001f, 10000.0f);
        scaleV = std::clamp(scaleV, 0.0001f, 10000.0f);
        uv.scaleU = scaleU;
        uv.scaleV = scaleV;
        const QJsonValue textureRotation = textureTransform.value(
            QStringLiteral("rotation"));
        float rotationRadians = 0.0f;
        if (textureRotation.isDouble() &&
            std::isfinite(textureRotation.toDouble())) {
          const double normalizedRotation = std::remainder(
              textureRotation.toDouble(),
              2.0 * std::numbers::pi_v<double>);
          rotationRadians = static_cast<float>(normalizedRotation);
          uv.rotationDegrees = static_cast<float>(
              normalizedRotation * radiansToDegrees);
          uv.hasTransform = true;
        }
        const float cosine = std::cos(rotationRadians);
        const float sine = std::sin(rotationRadians);
        // Material texture transforms rotate around UV center. Convert the
        // glTF origin-based T*R*S transform into that representation.
        uv.offsetU = gltfOffsetU +
            0.5f * (cosine * scaleU - sine * scaleV) - 0.5f;
        uv.offsetV = gltfOffsetV +
            0.5f * (sine * scaleU + cosine * scaleV) - 0.5f;
        uv.hasTransform = uv.hasTransform || hasOffset || hasScale;
        if (textureTransform.value(QStringLiteral("texCoord")).isDouble()) {
          uv.uvSet = std::clamp(textureTransform.value(
              QStringLiteral("texCoord")).toInt(0), 0, 1);
          uv.hasTransform = true;
        }
      }
    }
  }

  void detectTexturesFromTinyObj(const QString& modelPath,
                                 const tinyobj::ObjReader& reader)
  {
    importedPbrMaterials_.clear();
    const auto& materials = reader.GetMaterials();
    if (materials.empty()) {
      return;
    }

    importedPbrMaterials_.reserve(materials.size());
    const auto finiteClamped = [](double value, float minimum, float maximum,
                                  float fallback) {
      if (!std::isfinite(value)) return fallback;
      return std::clamp(static_cast<float>(value), minimum, maximum);
    };
    const auto captureTexture = [&](const std::string& path,
                                    const tinyobj::texture_option_t& options,
                                    UniString* destination,
                                    MeshImporter::ImportedPbrTextureTransform* uv) {
      if (path.empty()) return;
      const QString resolved = resolveTexturePath(
          modelPath, QString::fromUtf8(path.data(), static_cast<int>(path.size())));
      if (resolved.isEmpty()) return;
      *destination = UniString::fromQString(resolved);
      uv->scaleU = finiteClamped(options.scale[0], 0.0001f, 10000.0f, 1.0f);
      uv->scaleV = finiteClamped(options.scale[1], 0.0001f, 10000.0f, 1.0f);
      uv->offsetU = finiteClamped(options.origin_offset[0], -1000000.0f,
                                  1000000.0f, 0.0f);
      uv->offsetV = finiteClamped(options.origin_offset[1], -1000000.0f,
                                  1000000.0f, 0.0f);
      uv->hasTransform = std::abs(uv->scaleU - 1.0f) > 1.0e-6f ||
                         std::abs(uv->scaleV - 1.0f) > 1.0e-6f ||
                         std::abs(uv->offsetU) > 1.0e-6f ||
                         std::abs(uv->offsetV) > 1.0e-6f;
    };

    for (const auto& material : materials) {
      MeshImporter::ImportedPbrMaterial imported;
      imported.name = UniString::fromQString(QString::fromUtf8(
          material.name.data(), static_cast<int>(material.name.size())));
      imported.baseColor[0] = finiteClamped(material.diffuse[0], 0.0f, 1.0f, 1.0f);
      imported.baseColor[1] = finiteClamped(material.diffuse[1], 0.0f, 1.0f, 1.0f);
      imported.baseColor[2] = finiteClamped(material.diffuse[2], 0.0f, 1.0f, 1.0f);
      if (imported.baseColor[0] <= 1.0e-6f &&
          imported.baseColor[1] <= 1.0e-6f &&
          imported.baseColor[2] <= 1.0e-6f) {
        imported.baseColor[0] = 1.0f;
        imported.baseColor[1] = 1.0f;
        imported.baseColor[2] = 1.0f;
      }
      imported.baseColor[3] = 1.0f;
      imported.hasBaseColor = true;
      imported.opacity = finiteClamped(material.dissolve, 0.0f, 1.0f, 1.0f);
      imported.hasOpacity = true;
      imported.metallic = finiteClamped(material.metallic, 0.0f, 1.0f, 0.0f);
      imported.hasMetallic = true;
      const float mtlRoughness = finiteClamped(material.roughness, 0.0f, 1.0f, 0.0f);
      const float phongExponent = finiteClamped(material.shininess, 0.0f, 100000.0f, 1.0f);
      imported.roughness = mtlRoughness > 0.0f
          ? mtlRoughness
          : std::clamp(std::sqrt(2.0f / (phongExponent + 2.0f)), 0.04f, 1.0f);
      imported.hasRoughness = true;
      imported.clearcoat = finiteClamped(material.clearcoat_thickness, 0.0f, 1.0f, 0.0f);
      imported.hasClearcoat = true;
      imported.clearcoatRoughness = finiteClamped(material.clearcoat_roughness, 0.0f, 1.0f, 0.03f);
      imported.hasClearcoatRoughness = true;
      imported.sheen = finiteClamped(material.sheen, 0.0f, 1.0f, 0.0f);
      imported.hasSheen = true;
      imported.anisotropy = finiteClamped(material.anisotropy, 0.0f, 1.0f, 0.0f);
      imported.hasAnisotropy = true;
      // tinyobjloader's MTL extension expresses anisor as turns in [0, 1].
      imported.anisotropyRotationDegrees =
          finiteClamped(material.anisotropy_rotation, 0.0f, 1.0f, 0.0f) * 360.0f;
      imported.hasAnisotropyRotation = true;
      float maxEmission = 0.0f;
      for (int channel = 0; channel < 3; ++channel) {
        imported.specularTint[channel] = finiteClamped(
            material.specular[channel], 0.0f, 1.0f, 1.0f);
        imported.emissionColor[channel] = finiteClamped(
            material.emission[channel], 0.0f, 100000.0f, 0.0f);
        maxEmission = std::max(maxEmission, imported.emissionColor[channel]);
      }
      if (maxEmission > 1.0f) {
        for (float& channel : imported.emissionColor) {
          channel /= maxEmission;
        }
      }
      imported.hasSpecularTint = imported.specularTint[0] > 1.0e-6f ||
                                 imported.specularTint[1] > 1.0e-6f ||
                                 imported.specularTint[2] > 1.0e-6f;
      imported.hasEmissionColor = true;
      imported.emissionStrength = maxEmission > 1.0f ? maxEmission : 1.0f;
      imported.hasEmissionStrength = true;
      const float sourceIor = finiteClamped(material.ior, 1.0f, 3.0f, 1.0f);
      if (sourceIor > 1.0f) {
        imported.ior = sourceIor;
        imported.hasIor = true;
      }

      captureTexture(material.diffuse_texname, material.diffuse_texopt,
                     &imported.baseColorTexture, &imported.baseColorUv);
      captureTexture(material.roughness_texname, material.roughness_texopt,
                     &imported.roughnessTexture, &imported.roughnessUv);
      captureTexture(material.metallic_texname, material.metallic_texopt,
                     &imported.metallicTexture, &imported.metallicUv);
      captureTexture(material.roughness_texname, material.roughness_texopt,
                     &imported.metallicRoughnessTexture,
                     &imported.metallicRoughnessUv);
      if (imported.metallicRoughnessTexture.toQString().isEmpty()) {
        captureTexture(material.metallic_texname, material.metallic_texopt,
                       &imported.metallicRoughnessTexture,
                       &imported.metallicRoughnessUv);
      }
      captureTexture(material.normal_texname, material.normal_texopt,
                     &imported.normalTexture, &imported.normalUv);
      if (imported.normalTexture.toQString().isEmpty()) {
        captureTexture(material.bump_texname, material.bump_texopt,
                       &imported.normalTexture, &imported.normalUv);
      }
      captureTexture(material.emissive_texname, material.emissive_texopt,
                     &imported.emissionTexture, &imported.emissionUv);
      captureTexture(material.ambient_texname, material.ambient_texopt,
                     &imported.occlusionTexture, &imported.occlusionUv);
      captureTexture(material.alpha_texname, material.alpha_texopt,
                     &imported.opacityTexture, &imported.opacityUv);
      importedPbrMaterials_.push_back(std::move(imported));

      const auto assignTexture = [&](const std::string& path, auto&& setter,
                                     const char* label) {
        const QString candidate = QString::fromUtf8(path.data(), static_cast<int>(path.size()));
        if (candidate.isEmpty()) {
          return;
        }
        const QString resolved = resolveTexturePath(modelPath, candidate);
        if (resolved.isEmpty()) {
          return;
        }
        setter(resolved);
        qDebug() << "[MeshImporter] tinyobj" << label << ":" << resolved;
      };

      if (lastBaseColorTexture_.isEmpty()) {
        assignTexture(material.diffuse_texname,
                      [&](const QString& p) { setLastBaseColorTexture(p); },
                      "base color texture");
        if (lastBaseColorTexture_.isEmpty()) {
          assignTexture(material.ambient_texname,
                        [&](const QString& p) { setLastBaseColorTexture(p); },
                        "base color texture");
        }
      }
      if (lastMetallicRoughnessTexture_.isEmpty()) {
        assignTexture(material.roughness_texname,
                      [&](const QString& p) { setLastMetallicRoughnessTexture(p); },
                      "metallic-roughness texture");
        if (lastMetallicRoughnessTexture_.isEmpty()) {
          assignTexture(material.metallic_texname,
                        [&](const QString& p) { setLastMetallicRoughnessTexture(p); },
                        "metallic-roughness texture");
        }
      }
      if (lastNormalTexture_.isEmpty()) {
        assignTexture(material.normal_texname,
                      [&](const QString& p) { setLastNormalTexture(p); },
                      "normal texture");
        if (lastNormalTexture_.isEmpty()) {
          assignTexture(material.bump_texname,
                        [&](const QString& p) { setLastNormalTexture(p); },
                        "normal texture");
        }
      }
      if (lastEmissionTexture_.isEmpty()) {
        assignTexture(material.emissive_texname,
                      [&](const QString& p) { setLastEmissionTexture(p); },
                      "emission texture");
      }
      if (lastOpacityTexture_.isEmpty()) {
        assignTexture(material.alpha_texname,
                      [&](const QString& p) { setLastOpacityTexture(p); },
                      "opacity texture");
      }
    }
  }

  SharedPtr<Mesh> loadWithGltf(const QString& path) {
    lastBackend_ = MeshImporter::Backend::Gltf;
    lastError_.clear();
    lastBaseColorTexture_.clear();
    lastMetallicRoughnessTexture_.clear();
    lastNormalTexture_.clear();
    lastEmissionTexture_.clear();
    lastOcclusionTexture_.clear();
    lastOpacityTexture_.clear();
    lastClearcoatRoughnessTexture_.clear();
    importedPbrMaterials_.clear();
    importedCameras_.clear();
    importedLights_.clear();
    sourceMeshes_.clear();
    hasLastMetallicFactor_ = false;
    hasLastRoughnessFactor_ = false;
    hasLastClearcoatFactor_ = false;
    hasLastClearcoatRoughnessFactor_ = false;
    hasLastTransmissionFactor_ = false;
    hasLastIorFactor_ = false;
    hasLastSheenFactor_ = false;
    hasLastSheenRoughnessFactor_ = false;

    const auto fail = [&](const QString& reason) -> SharedPtr<Mesh> {
      lastError_ = QStringLiteral("glTF: %1").arg(reason);
      qWarning() << "glTF import failed:" << path << lastError_;
      return nullptr;
    };

    const QByteArray pathUtf8 = path.toUtf8();
    Diligent::GLTF::DocumentLoadInfo loadInfo;
    loadInfo.FileName = pathUtf8.constData();
    loadInfo.DecodeImages = false;
    loadInfo.ResolveExternalPaths = true;

    try {
      Diligent::GLTF::Document document{loadInfo};
      const tinygltf::Model& model = document.GetModel();
      if (model.meshes.empty()) {
        return fail(QStringLiteral("document contains no meshes"));
      }

      const auto linearToSrgb = [](float value) {
        const float linear = std::clamp(value, 0.0f, 1.0f);
        return linear <= 0.0031308f
            ? linear * 12.92f
            : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
      };
      const auto componentCountForType = [](int type) {
        switch (type) {
          case TINYGLTF_TYPE_SCALAR: return 1;
          case TINYGLTF_TYPE_VEC2: return 2;
          case TINYGLTF_TYPE_VEC3: return 3;
          case TINYGLTF_TYPE_VEC4: return 4;
          default: return 0;
        }
      };
      const auto componentSizeForType = [](int type) {
        switch (type) {
          case TINYGLTF_COMPONENT_TYPE_BYTE:
          case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: return 1;
          case TINYGLTF_COMPONENT_TYPE_SHORT:
          case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: return 2;
          case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
          case TINYGLTF_COMPONENT_TYPE_FLOAT: return 4;
          default: return 0;
        }
      };
      const auto decodeAccessor = [&](int accessorIndex, int requiredComponents,
                                      QVector<float>* output,
                                      QString* error) {
        if (accessorIndex < 0 ||
            accessorIndex >= static_cast<int>(model.accessors.size())) {
          *error = QStringLiteral("attribute accessor index is out of range");
          return false;
        }
        const tinygltf::Accessor& accessor =
            model.accessors[static_cast<std::size_t>(accessorIndex)];
        if (accessor.sparse.isSparse || accessor.bufferView < 0 ||
            accessor.bufferView >= static_cast<int>(model.bufferViews.size())) {
          *error = QStringLiteral("sparse or bufferless accessors are not supported");
          return false;
        }
        const int components = componentCountForType(accessor.type);
        const int componentSize = componentSizeForType(accessor.componentType);
        if (components == 0 || componentSize == 0 ||
            (requiredComponents > 0 && components != requiredComponents) ||
            accessor.count > static_cast<std::size_t>(
                std::numeric_limits<int>::max() / components)) {
          *error = QStringLiteral("unsupported accessor type or size");
          return false;
        }
        const tinygltf::BufferView& view =
            model.bufferViews[static_cast<std::size_t>(accessor.bufferView)];
        if (view.buffer < 0 ||
            view.buffer >= static_cast<int>(model.buffers.size())) {
          *error = QStringLiteral("buffer view points outside the document");
          return false;
        }
        const tinygltf::Buffer& buffer =
            model.buffers[static_cast<std::size_t>(view.buffer)];
        const int stride = accessor.ByteStride(view);
        const std::size_t elementSize =
            static_cast<std::size_t>(components * componentSize);
        if (stride < static_cast<int>(elementSize) ||
            view.byteOffset > buffer.data.size() ||
            view.byteLength > buffer.data.size() - view.byteOffset ||
            accessor.byteOffset > view.byteLength) {
          *error = QStringLiteral("accessor byte range is invalid");
          return false;
        }
        const std::size_t available = view.byteLength - accessor.byteOffset;
        if (accessor.count > 0 &&
            (elementSize > available ||
             accessor.count - 1 >
                 (available - elementSize) / static_cast<std::size_t>(stride))) {
          *error = QStringLiteral("accessor data exceeds its buffer view");
          return false;
        }
        const std::size_t valueCount = accessor.count *
            static_cast<std::size_t>(components);
        output->resize(static_cast<qsizetype>(valueCount));
        const unsigned char* data = buffer.data.data() + view.byteOffset +
                                    accessor.byteOffset;
        const auto convertComponent = [&](const unsigned char* source) {
          switch (accessor.componentType) {
            case TINYGLTF_COMPONENT_TYPE_FLOAT: {
              float value = 0.0f;
              std::memcpy(&value, source, sizeof(value));
              return value;
            }
            case TINYGLTF_COMPONENT_TYPE_BYTE: {
              std::int8_t value = 0;
              std::memcpy(&value, source, sizeof(value));
              return accessor.normalized
                  ? std::max(-1.0f, static_cast<float>(value) / 127.0f)
                  : static_cast<float>(value);
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
              std::uint8_t value = 0;
              std::memcpy(&value, source, sizeof(value));
              return accessor.normalized
                  ? static_cast<float>(value) / 255.0f
                  : static_cast<float>(value);
            }
            case TINYGLTF_COMPONENT_TYPE_SHORT: {
              std::int16_t value = 0;
              std::memcpy(&value, source, sizeof(value));
              return accessor.normalized
                  ? std::max(-1.0f, static_cast<float>(value) / 32767.0f)
                  : static_cast<float>(value);
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
              std::uint16_t value = 0;
              std::memcpy(&value, source, sizeof(value));
              return accessor.normalized
                  ? static_cast<float>(value) / 65535.0f
                  : static_cast<float>(value);
            }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
              std::uint32_t value = 0;
              std::memcpy(&value, source, sizeof(value));
              return accessor.normalized
                  ? static_cast<float>(static_cast<double>(value) /
                                       4294967295.0)
                  : static_cast<float>(value);
            }
            default: return 0.0f;
          }
        };
        for (std::size_t element = 0; element < accessor.count; ++element) {
          for (int component = 0; component < components; ++component) {
            const std::size_t sourceOffset = element *
                static_cast<std::size_t>(stride) +
                static_cast<std::size_t>(component * componentSize);
            const float value = convertComponent(data + sourceOffset);
            if (!std::isfinite(value)) {
              *error = QStringLiteral("accessor contains a non-finite value");
              return false;
            }
            (*output)[static_cast<qsizetype>(element * components + component)] =
                value;
          }
        }
        return true;
      };

      QVector<QString> texturePaths(
          static_cast<qsizetype>(model.textures.size()));
      QVector<quint8> texturePathResolved(
          static_cast<qsizetype>(model.textures.size()), 0);
      QString textureError;
      const auto texturePath = [&](int textureIndex) -> QString {
        if (textureIndex < 0 ||
            textureIndex >= static_cast<int>(model.textures.size())) {
          return {};
        }
        if (texturePathResolved[textureIndex]) {
          return texturePaths[textureIndex];
        }
        texturePathResolved[textureIndex] = 1;
        Diligent::GLTF::TextureSourceInfo source;
        if (!document.GetTextureSourceInfo(
                static_cast<Diligent::Uint32>(textureIndex), source)) {
          textureError = QStringLiteral("texture source is invalid");
          return {};
        }
        if (!source.URI.empty()) {
          const QString resolved = QString::fromUtf8(source.URI.c_str());
          if (QFileInfo(resolved).isFile()) {
            texturePaths[textureIndex] = QDir::cleanPath(resolved);
            return texturePaths[textureIndex];
          }
          textureError = QStringLiteral("external texture is missing: %1")
                             .arg(resolved);
          return {};
        }
        if (!source.pData || source.DataSize == 0 ||
            source.DataSize > static_cast<Diligent::Uint64>(
                std::numeric_limits<qint64>::max()) ||
            source.ImageIndex < 0 ||
            source.ImageIndex >= static_cast<int>(model.images.size())) {
          textureError = QStringLiteral("embedded texture data is invalid");
          return {};
        }
        if (!embeddedTextureDirectory_) {
          embeddedTextureDirectory_ = new QTemporaryDir(
              QDir::tempPath() + QStringLiteral("/ArtifactModelTextures-XXXXXX"));
          if (!embeddedTextureDirectory_->isValid()) {
            delete embeddedTextureDirectory_;
            embeddedTextureDirectory_ = nullptr;
            textureError = QStringLiteral("cannot create embedded texture cache");
            return {};
          }
        }
        const tinygltf::Image& image =
            model.images[static_cast<std::size_t>(source.ImageIndex)];
        QString suffix;
        const QString mimeType = QString::fromStdString(image.mimeType)
                                     .toLower();
        if (mimeType == QStringLiteral("image/png")) suffix = QStringLiteral("png");
        else if (mimeType == QStringLiteral("image/jpeg")) suffix = QStringLiteral("jpg");
        else if (mimeType == QStringLiteral("image/webp")) suffix = QStringLiteral("webp");
        else if (mimeType == QStringLiteral("image/ktx2")) suffix = QStringLiteral("ktx2");
        else {
          textureError = QStringLiteral("unsupported embedded texture type: %1")
                             .arg(mimeType);
          return {};
        }
        const QString outputPath = embeddedTextureDirectory_->filePath(
            QStringLiteral("gltf-image-%1.%2").arg(source.ImageIndex).arg(suffix));
        QFile output(outputPath);
        if (!output.open(QIODevice::WriteOnly) ||
            output.write(static_cast<const char*>(source.pData),
                         static_cast<qint64>(source.DataSize)) !=
                static_cast<qint64>(source.DataSize)) {
          textureError = QStringLiteral("cannot extract embedded texture");
          return {};
        }
        texturePaths[textureIndex] = outputPath;
        return outputPath;
      };

      const auto assignTexture = [&](int textureIndex, int texCoord,
                                     UniString* destination,
                                     MeshImporter::ImportedPbrTextureTransform* uv) {
        if (!destination || !uv || textureIndex < 0) return;
        const QString resolved = texturePath(textureIndex);
        if (resolved.isEmpty()) return;
        *destination = UniString::fromQString(resolved);
        uv->uvSet = std::clamp(texCoord, 0, 1);
        uv->hasTransform = uv->uvSet != 0;
      };

      importedPbrMaterials_.reserve(std::max<std::size_t>(
          1, model.materials.size()));
      for (const tinygltf::Material& sourceMaterial : model.materials) {
        MeshImporter::ImportedPbrMaterial material;
        material.name = UniString::fromQString(
            QString::fromStdString(sourceMaterial.name));
        material.hasBaseColor = true;
        material.hasMetallic = true;
        material.hasRoughness = true;
        const auto& pbr = sourceMaterial.pbrMetallicRoughness;
        if (pbr.baseColorFactor.size() >= 4) {
          for (int component = 0; component < 3; ++component) {
            material.baseColor[component] = linearToSrgb(static_cast<float>(
                pbr.baseColorFactor[static_cast<std::size_t>(component)]));
          }
          material.baseColor[3] = static_cast<float>(pbr.baseColorFactor[3]);
        }
        material.metallic = std::clamp(
            static_cast<float>(pbr.metallicFactor), 0.0f, 1.0f);
        material.roughness = std::clamp(
            static_cast<float>(pbr.roughnessFactor), 0.0f, 1.0f);
        assignTexture(pbr.baseColorTexture.index,
                      pbr.baseColorTexture.texCoord,
                      &material.baseColorTexture, &material.baseColorUv);
        assignTexture(pbr.metallicRoughnessTexture.index,
                      pbr.metallicRoughnessTexture.texCoord,
                      &material.metallicRoughnessTexture,
                      &material.metallicRoughnessUv);
        assignTexture(sourceMaterial.normalTexture.index,
                      sourceMaterial.normalTexture.texCoord,
                      &material.normalTexture, &material.normalUv);
        assignTexture(sourceMaterial.occlusionTexture.index,
                      sourceMaterial.occlusionTexture.texCoord,
                      &material.occlusionTexture, &material.occlusionUv);
        assignTexture(sourceMaterial.emissiveTexture.index,
                      sourceMaterial.emissiveTexture.texCoord,
                      &material.emissionTexture, &material.emissionUv);
        if (sourceMaterial.emissiveFactor.size() >= 3) {
          material.hasEmissionColor = true;
          for (int component = 0; component < 3; ++component) {
            material.emissionColor[component] = linearToSrgb(
                static_cast<float>(sourceMaterial.emissiveFactor[
                    static_cast<std::size_t>(component)]));
          }
        }
        importedPbrMaterials_.push_back(std::move(material));
      }
      if (importedPbrMaterials_.empty()) {
        importedPbrMaterials_.emplace_back();
      }
      if (!importedPbrMaterials_.empty()) {
        const auto& first = importedPbrMaterials_.front();
        lastBaseColorTexture_ = first.baseColorTexture.toQString();
        lastMetallicRoughnessTexture_ =
            first.metallicRoughnessTexture.toQString();
        lastNormalTexture_ = first.normalTexture.toQString();
        lastEmissionTexture_ = first.emissionTexture.toQString();
        lastOcclusionTexture_ = first.occlusionTexture.toQString();
        hasLastMetallicFactor_ = first.hasMetallic;
        lastMetallicFactor_ = first.metallic;
        hasLastRoughnessFactor_ = first.hasRoughness;
        lastRoughnessFactor_ = first.roughness;
      }
      if (!textureError.isEmpty()) return fail(textureError);

      struct MeshInstance {
        int meshIndex = -1;
        QMatrix4x4 transform;
      };
      QVector<MeshInstance> meshInstances;
      QString traversalError;
      const auto nodeTransform = [](const tinygltf::Node& node) {
        QMatrix4x4 transform;
        if (node.matrix.size() == 16) {
          for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
              transform(row, column) = static_cast<float>(
                  node.matrix[static_cast<std::size_t>(column * 4 + row)]);
            }
          }
          return transform;
        }
        transform.setToIdentity();
        if (node.translation.size() == 3) {
          transform.translate(
              static_cast<float>(node.translation[0]),
              static_cast<float>(node.translation[1]),
              static_cast<float>(node.translation[2]));
        }
        if (node.rotation.size() == 4) {
          QQuaternion rotation(
              static_cast<float>(node.rotation[3]),
              static_cast<float>(node.rotation[0]),
              static_cast<float>(node.rotation[1]),
              static_cast<float>(node.rotation[2]));
          if (rotation.lengthSquared() > 1.0e-12f) {
            transform.rotate(rotation.normalized());
          }
        }
        if (node.scale.size() == 3) {
          transform.scale(
              static_cast<float>(node.scale[0]),
              static_cast<float>(node.scale[1]),
              static_cast<float>(node.scale[2]));
        }
        return transform;
      };
      QVector<quint8> visiting(static_cast<qsizetype>(model.nodes.size()), 0);
      const auto visitNode = [&](auto&& self, int nodeIndex,
                                 const QMatrix4x4& parentTransform) -> bool {
        if (nodeIndex < 0 ||
            nodeIndex >= static_cast<int>(model.nodes.size())) {
          traversalError = QStringLiteral("node index is out of range");
          return false;
        }
        if (visiting[nodeIndex]) {
          traversalError = QStringLiteral("node hierarchy contains a cycle");
          return false;
        }
        visiting[nodeIndex] = 1;
        const tinygltf::Node& node =
            model.nodes[static_cast<std::size_t>(nodeIndex)];
        const QMatrix4x4 world = parentTransform * nodeTransform(node);
        if (node.mesh >= 0) {
          if (node.mesh >= static_cast<int>(model.meshes.size())) {
            traversalError = QStringLiteral("node mesh index is out of range");
            visiting[nodeIndex] = 0;
            return false;
          }
          meshInstances.push_back({node.mesh, world});
        }
        for (const int child : node.children) {
          if (!self(self, child, world)) {
            visiting[nodeIndex] = 0;
            return false;
          }
        }
        visiting[nodeIndex] = 0;
        return true;
      };
      QMatrix4x4 identity;
      if (!model.scenes.empty()) {
        int sceneIndex = model.defaultScene;
        if (sceneIndex < 0 || sceneIndex >= static_cast<int>(model.scenes.size())) {
          sceneIndex = 0;
        }
        for (const int rootNode :
             model.scenes[static_cast<std::size_t>(sceneIndex)].nodes) {
          if (!visitNode(visitNode, rootNode, identity)) {
            return fail(traversalError);
          }
        }
      } else if (!model.nodes.empty()) {
        QVector<quint8> isChild(static_cast<qsizetype>(model.nodes.size()), 0);
        for (const tinygltf::Node& node : model.nodes) {
          for (const int child : node.children) {
            if (child >= 0 && child < isChild.size()) isChild[child] = 1;
          }
        }
        for (int nodeIndex = 0; nodeIndex < isChild.size(); ++nodeIndex) {
          if (!isChild[nodeIndex] && !visitNode(visitNode, nodeIndex, identity)) {
            return fail(traversalError);
          }
        }
      }
      if (meshInstances.isEmpty() && model.nodes.empty()) {
        for (int meshIndex = 0;
             meshIndex < static_cast<int>(model.meshes.size()); ++meshIndex) {
          meshInstances.push_back({meshIndex, identity});
        }
      }
      if (meshInstances.isEmpty()) {
        return fail(QStringLiteral("active scene contains no mesh instances"));
      }

      struct DecodedPrimitive {
        QVector<QVector3D> positions;
        QVector<QVector3D> normals;
        QVector<QVector2D> uv0;
        QVector<QVector2D> uv1;
        QVector<QVector4D> tangents;
        QVector<QVector4D> colors;
        QVector<std::uint32_t> triangleIndices;
        int materialIndex = 0;
      };
      QVector<DecodedPrimitive> primitives;
      QString decodeError;
      bool hasUv1 = false;
      bool hasTangents = false;
      for (const MeshInstance& instance : meshInstances) {
        const tinygltf::Mesh& sourceMesh =
            model.meshes[static_cast<std::size_t>(instance.meshIndex)];
        for (const tinygltf::Primitive& sourcePrimitive : sourceMesh.primitives) {
          const int mode = sourcePrimitive.mode < 0
              ? TINYGLTF_MODE_TRIANGLES : sourcePrimitive.mode;
          if (mode != TINYGLTF_MODE_TRIANGLES &&
              mode != TINYGLTF_MODE_TRIANGLE_STRIP &&
              mode != TINYGLTF_MODE_TRIANGLE_FAN) {
            continue;
          }
          const auto positionAttribute =
              sourcePrimitive.attributes.find("POSITION");
          if (positionAttribute == sourcePrimitive.attributes.end()) continue;
          QVector<float> positionValues;
          if (!decodeAccessor(positionAttribute->second, 3,
                              &positionValues, &decodeError)) {
            return fail(decodeError);
          }
          const qsizetype vertexCount = positionValues.size() / 3;
          if (vertexCount == 0) continue;

          DecodedPrimitive decoded;
          decoded.positions.reserve(vertexCount);
          for (qsizetype vertex = 0; vertex < vertexCount; ++vertex) {
            const qsizetype offset = vertex * 3;
            const QVector3D position(positionValues[offset],
                                     positionValues[offset + 1],
                                     positionValues[offset + 2]);
            decoded.positions.push_back(instance.transform.map(position));
          }

          const auto readVectorAttribute = [&](const char* semantic,
                                               int components,
                                               QVector<float>* values) {
            const auto attribute = sourcePrimitive.attributes.find(semantic);
            if (attribute == sourcePrimitive.attributes.end()) return true;
            if (!decodeAccessor(attribute->second, components, values,
                                &decodeError)) {
              return false;
            }
            return values->size() == vertexCount * components;
          };
          QVector<float> normalValues;
          if (!readVectorAttribute("NORMAL", 3, &normalValues)) {
            return fail(decodeError.isEmpty()
                ? QStringLiteral("NORMAL count does not match POSITION")
                : decodeError);
          }
          QVector<float> uvValues;
          if (!readVectorAttribute("TEXCOORD_0", 2, &uvValues)) {
            return fail(decodeError.isEmpty()
                ? QStringLiteral("TEXCOORD_0 count does not match POSITION")
                : decodeError);
          }
          QVector<float> uv1Values;
          if (!readVectorAttribute("TEXCOORD_1", 2, &uv1Values)) {
            return fail(decodeError.isEmpty()
                ? QStringLiteral("TEXCOORD_1 count does not match POSITION")
                : decodeError);
          }
          QVector<float> tangentValues;
          if (!readVectorAttribute("TANGENT", 4, &tangentValues)) {
            return fail(decodeError.isEmpty()
                ? QStringLiteral("TANGENT count does not match POSITION")
                : decodeError);
          }
          QVector<float> colorValues;
          const auto colorAttribute =
              sourcePrimitive.attributes.find("COLOR_0");
          int colorComponents = 0;
          if (colorAttribute != sourcePrimitive.attributes.end()) {
            if (colorAttribute->second < 0 || colorAttribute->second >=
                    static_cast<int>(model.accessors.size())) {
              return fail(QStringLiteral("COLOR_0 accessor index is out of range"));
            }
            colorComponents = componentCountForType(model.accessors[
                static_cast<std::size_t>(colorAttribute->second)].type);
            if ((colorComponents != 3 && colorComponents != 4) ||
                !decodeAccessor(colorAttribute->second, colorComponents,
                                &colorValues, &decodeError) ||
                colorValues.size() != vertexCount * colorComponents) {
              return fail(decodeError.isEmpty()
                  ? QStringLiteral("COLOR_0 data is invalid") : decodeError);
            }
          }

          QVector<float> indexValues;
          if (sourcePrimitive.indices >= 0) {
            if (!decodeAccessor(sourcePrimitive.indices, 1,
                                &indexValues, &decodeError)) {
              return fail(decodeError);
            }
          } else {
            indexValues.resize(vertexCount);
            for (qsizetype index = 0; index < vertexCount; ++index) {
              indexValues[index] = static_cast<float>(index);
            }
          }
          QVector<std::uint32_t> indices;
          indices.reserve(indexValues.size());
          for (const float index : indexValues) {
            if (index < 0.0f || index >= static_cast<float>(vertexCount) ||
                std::floor(index) != index) {
              return fail(QStringLiteral("primitive index is out of range"));
            }
            indices.push_back(static_cast<std::uint32_t>(index));
          }
          if (mode == TINYGLTF_MODE_TRIANGLES) {
            if (indices.size() % 3 != 0) {
              return fail(QStringLiteral("triangle index count is not divisible by three"));
            }
            decoded.triangleIndices = indices;
          } else if (mode == TINYGLTF_MODE_TRIANGLE_STRIP) {
            for (qsizetype index = 2; index < indices.size(); ++index) {
              if ((index & 1) == 0) {
                decoded.triangleIndices.push_back(indices[index - 2]);
                decoded.triangleIndices.push_back(indices[index - 1]);
              } else {
                decoded.triangleIndices.push_back(indices[index - 1]);
                decoded.triangleIndices.push_back(indices[index - 2]);
              }
              decoded.triangleIndices.push_back(indices[index]);
            }
          } else {
            for (qsizetype index = 2; index < indices.size(); ++index) {
              decoded.triangleIndices.push_back(indices[0]);
              decoded.triangleIndices.push_back(indices[index - 1]);
              decoded.triangleIndices.push_back(indices[index]);
            }
          }
          if (decoded.triangleIndices.isEmpty()) continue;
          if (instance.transform.determinant() < 0.0f) {
            for (qsizetype index = 0;
                 index + 2 < decoded.triangleIndices.size(); index += 3) {
              std::swap(decoded.triangleIndices[index + 1],
                        decoded.triangleIndices[index + 2]);
            }
          }

          const QMatrix3x3 normalMatrix = instance.transform.normalMatrix();
          if (!normalValues.isEmpty()) {
            decoded.normals.reserve(vertexCount);
            for (qsizetype vertex = 0; vertex < vertexCount; ++vertex) {
              const qsizetype offset = vertex * 3;
              QVector3D normal(
                  normalValues[offset], normalValues[offset + 1],
                  normalValues[offset + 2]);
              normal = QVector3D(
                  normalMatrix(0, 0) * normal.x() +
                      normalMatrix(0, 1) * normal.y() +
                      normalMatrix(0, 2) * normal.z(),
                  normalMatrix(1, 0) * normal.x() +
                      normalMatrix(1, 1) * normal.y() +
                      normalMatrix(1, 2) * normal.z(),
                  normalMatrix(2, 0) * normal.x() +
                      normalMatrix(2, 1) * normal.y() +
                      normalMatrix(2, 2) * normal.z());
              if (normal.lengthSquared() > 1.0e-12f) normal.normalize();
              decoded.normals.push_back(normal);
            }
          } else {
            decoded.normals.fill(QVector3D(), vertexCount);
            for (qsizetype index = 0;
                 index + 2 < decoded.triangleIndices.size(); index += 3) {
              const auto a = decoded.triangleIndices[index];
              const auto b = decoded.triangleIndices[index + 1];
              const auto c = decoded.triangleIndices[index + 2];
              const QVector3D faceNormal = QVector3D::crossProduct(
                  decoded.positions[b] - decoded.positions[a],
                  decoded.positions[c] - decoded.positions[a]);
              decoded.normals[a] += faceNormal;
              decoded.normals[b] += faceNormal;
              decoded.normals[c] += faceNormal;
            }
            for (QVector3D& normal : decoded.normals) {
              if (normal.lengthSquared() > 1.0e-12f) normal.normalize();
              else normal = QVector3D(0.0f, 1.0f, 0.0f);
            }
          }
          if (!uvValues.isEmpty()) {
            decoded.uv0.reserve(vertexCount);
            for (qsizetype vertex = 0; vertex < vertexCount; ++vertex) {
              decoded.uv0.push_back(QVector2D(
                  uvValues[vertex * 2], uvValues[vertex * 2 + 1]));
            }
          }
          if (!uv1Values.isEmpty()) {
            decoded.uv1.reserve(vertexCount);
            for (qsizetype vertex = 0; vertex < vertexCount; ++vertex) {
              decoded.uv1.push_back(QVector2D(
                  uv1Values[vertex * 2], uv1Values[vertex * 2 + 1]));
            }
            hasUv1 = true;
          }
          if (!tangentValues.isEmpty()) {
            decoded.tangents.reserve(vertexCount);
            for (qsizetype vertex = 0; vertex < vertexCount; ++vertex) {
              const qsizetype offset = vertex * 4;
              QVector3D tangent = instance.transform.mapVector(QVector3D(
                  tangentValues[offset], tangentValues[offset + 1],
                  tangentValues[offset + 2]));
              tangent -= decoded.normals[vertex] *
                  QVector3D::dotProduct(decoded.normals[vertex], tangent);
              if (tangent.lengthSquared() > 1.0e-12f) tangent.normalize();
              else tangent = QVector3D(1.0f, 0.0f, 0.0f);
              const float transformHandedness =
                  instance.transform.determinant() < 0.0f ? -1.0f : 1.0f;
              const float handedness =
                  (tangentValues[offset + 3] < 0.0f ? -1.0f : 1.0f) *
                  transformHandedness;
              decoded.tangents.push_back(QVector4D(tangent, handedness));
            }
            hasTangents = true;
          }
          if (colorComponents > 0) {
            decoded.colors.reserve(vertexCount);
            for (qsizetype vertex = 0; vertex < vertexCount; ++vertex) {
              const qsizetype offset = vertex * colorComponents;
              decoded.colors.push_back(QVector4D(
                  colorValues[offset], colorValues[offset + 1],
                  colorValues[offset + 2],
                  colorComponents == 4 ? colorValues[offset + 3] : 1.0f));
            }
          }
          decoded.materialIndex = sourcePrimitive.material >= 0 &&
                  sourcePrimitive.material <
                      static_cast<int>(importedPbrMaterials_.size())
              ? sourcePrimitive.material : 0;
          primitives.push_back(std::move(decoded));
        }
      }
      if (primitives.isEmpty()) {
        return fail(QStringLiteral("active scene contains no triangle primitives"));
      }

      std::size_t totalVertexCount = 0;
      for (const DecodedPrimitive& primitive : primitives) {
        totalVertexCount += static_cast<std::size_t>(primitive.positions.size());
        if (totalVertexCount > static_cast<std::size_t>(
                std::numeric_limits<int>::max())) {
          return fail(QStringLiteral("mesh exceeds the vertex-count limit"));
        }
      }
      auto mesh = makeShared<Mesh>();
      mesh->setVertexCount(static_cast<int>(totalVertexCount));
      auto positionAttribute =
          mesh->vertexAttributes().add<QVector3D>("position");
      auto normalAttribute =
          mesh->vertexAttributes().add<QVector3D>("normal");
      auto uvAttribute = mesh->vertexAttributes().add<QVector2D>("uv");
      auto colorAttribute = mesh->vertexAttributes().add<QVector4D>("color");
      auto uv1Attribute = hasUv1
          ? mesh->vertexAttributes().add<QVector2D>("uv1")
          : SharedPtr<MeshAttribute<QVector2D>>{};
      auto tangentAttribute = hasTangents
          ? mesh->vertexAttributes().add<QVector4D>("tangent")
          : SharedPtr<MeshAttribute<QVector4D>>{};

      int vertexOffset = 0;
      int indexOffset = 0;
      for (const DecodedPrimitive& primitive : primitives) {
        const int primitiveVertexCount = primitive.positions.size();
        for (int vertex = 0; vertex < primitiveVertexCount; ++vertex) {
          (*positionAttribute)[vertexOffset + vertex] =
              primitive.positions[vertex];
          (*normalAttribute)[vertexOffset + vertex] =
              primitive.normals[vertex];
          (*uvAttribute)[vertexOffset + vertex] = vertex < primitive.uv0.size()
              ? primitive.uv0[vertex] : QVector2D();
          (*colorAttribute)[vertexOffset + vertex] =
              vertex < primitive.colors.size()
                  ? primitive.colors[vertex]
                  : QVector4D(1.0f, 1.0f, 1.0f, 1.0f);
          if (uv1Attribute) {
            (*uv1Attribute)[vertexOffset + vertex] =
                vertex < primitive.uv1.size()
                    ? primitive.uv1[vertex]
                    : (vertex < primitive.uv0.size()
                        ? primitive.uv0[vertex] : QVector2D());
          }
          if (tangentAttribute) {
            (*tangentAttribute)[vertexOffset + vertex] =
                vertex < primitive.tangents.size()
                    ? primitive.tangents[vertex]
                    : QVector4D(1.0f, 0.0f, 0.0f, 1.0f);
          }
        }
        const int firstIndex = indexOffset;
        for (qsizetype index = 0;
             index + 2 < primitive.triangleIndices.size(); index += 3) {
          QVector<int> triangle;
          triangle.reserve(3);
          triangle.push_back(vertexOffset + static_cast<int>(
              primitive.triangleIndices[index]));
          triangle.push_back(vertexOffset + static_cast<int>(
              primitive.triangleIndices[index + 1]));
          triangle.push_back(vertexOffset + static_cast<int>(
              primitive.triangleIndices[index + 2]));
          mesh->addPolygon(triangle);
          indexOffset += 3;
        }
        if (indexOffset > firstIndex) {
          mesh->addMaterialSlot(firstIndex, indexOffset - firstIndex,
                                primitive.materialIndex);
        }
        vertexOffset += primitiveVertexCount;
      }
      mesh->updateBounds();
      return mesh;
    } catch (const std::exception& exception) {
      return fail(QString::fromUtf8(exception.what()));
    }
  }

  SharedPtr<Mesh> loadWithUfbx(const QString &path,
                              const double evaluationTime = -1.0,
                              const int clipIndex = 0) {
    lastBackend_ = MeshImporter::Backend::Ufbx;
    lastError_.clear();
    lastBaseColorTexture_.clear();
    lastMetallicRoughnessTexture_.clear();
    lastNormalTexture_.clear();
    lastEmissionTexture_.clear();
    lastOcclusionTexture_.clear();
    lastOpacityTexture_.clear();
    lastClearcoatRoughnessTexture_.clear();
    importedPbrMaterials_.clear();
    importedCameras_.clear();
    importedLights_.clear();
    hasLastMetallicFactor_ = false;
    lastMetallicFactor_ = 0.0f;
    hasLastRoughnessFactor_ = false;
    lastRoughnessFactor_ = 0.5f;
    hasLastClearcoatFactor_ = false;
    lastClearcoatFactor_ = 0.0f;
    hasLastClearcoatRoughnessFactor_ = false;
    lastClearcoatRoughnessFactor_ = 0.03f;
    hasLastTransmissionFactor_ = false;
    lastTransmissionFactor_ = 0.0f;
    hasLastIorFactor_ = false;
    lastIorFactor_ = 1.5f;
    hasLastSheenFactor_ = false;
    lastSheenFactor_ = 0.0f;
    hasLastSheenRoughnessFactor_ = false;
    lastSheenRoughnessFactor_ = 0.5f;

    // Detect glTF/glb from extension
    const QString lowerPath = path.toLower();
    const bool isGltf =
        lowerPath.endsWith(".gltf") || lowerPath.endsWith(".glb");
    const bool normalizeFbxUvOrigin = lowerPath.endsWith(".fbx");
    const QString backendLabel =
        isGltf ? QStringLiteral("glTF via ufbx") : QStringLiteral("ufbx");
    if (isGltf) {
      lastBackend_ = MeshImporter::Backend::UfbxGltf;
    }

    ufbx_load_opts opts = {};
    opts.generate_missing_normals = true;
    opts.retain_vertex_attrib_w = true;
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;

    QString normalizedPath = QFileInfo(path).canonicalFilePath();
    if (normalizedPath.isEmpty()) {
      normalizedPath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    }
    const bool reuseSourceScene = evaluationTime >= 0.0 &&
        cachedUfbxScene_ && cachedUfbxPath_ == normalizedPath;
    if (!reuseSourceScene) {
      ufbx_error error;
      const QByteArray pathUtf8 = path.toUtf8();
      ufbx_scene* loadedScene =
          ufbx_load_file(pathUtf8.constData(), &opts, &error);
      if (!loadedScene) {
        lastError_ =
            QStringLiteral("%1: %2")
                .arg(backendLabel)
                .arg(QStringView{QString::fromUtf8(error.description.data)});
        qWarning() << backendLabel << "failed to load:" << path << "-"
                   << error.description.data;
        return nullptr;
      }
      if (cachedUfbxScene_) {
        ufbx_free_scene(cachedUfbxScene_);
      }
      cachedUfbxScene_ = loadedScene;
      cachedUfbxPath_ = normalizedPath;
    }
    ufbx_scene* scene = cachedUfbxScene_;

    // Evaluate an animation stack before extracting skin clusters. The
    // default import path keeps the source scene untouched; timed imports
    // receive the evaluated node transforms used by geometry_to_world.
    ufbx_scene* sourceScene = scene;
    if (scene->anim_stacks.count > 0 &&
        (evaluationTime >= 0.0 || !std::isfinite(evaluationTime))) {
      const int requestedClip = std::max(0, clipIndex);
      const ufbx_anim_stack* stack = nullptr;
      const ufbx_anim_stack* lastValidStack = nullptr;
      int validClipIndex = 0;
      for (size_t stackIndex = 0; stackIndex < scene->anim_stacks.count;
           ++stackIndex) {
        const ufbx_anim_stack* candidate = scene->anim_stacks[stackIndex];
        if (!candidate) continue;
        lastValidStack = candidate;
        if (validClipIndex == requestedClip) {
          stack = candidate;
          break;
        }
        ++validClipIndex;
      }
      if (!stack) stack = lastValidStack;
      if (stack && stack->anim) {
        const double clipBegin = std::min(stack->time_begin,
                                          stack->time_end);
        const double clipEnd = std::max(stack->time_begin,
                                        stack->time_end);
        const double requestedTime = std::isfinite(evaluationTime)
            ? evaluationTime
            : clipBegin;
        const double sampleTime = std::clamp(
            requestedTime, clipBegin, clipEnd);
        ufbx_evaluate_opts evaluateOpts = {};
        ufbx_error evaluateError;
        if (ufbx_scene* evaluated = ufbx_evaluate_scene(
                scene, stack->anim, sampleTime, &evaluateOpts, &evaluateError)) {
          scene = evaluated;
        } else {
          qWarning() << backendLabel << "animation evaluation failed at"
                     << sampleTime << ":" << evaluateError.description.data;
        }
      }
    }

    auto mesh = makeShared<Mesh>();
    Mesh::SkinningMethod importedSkinningMethod =
        Mesh::SkinningMethod::LinearBlend;
    int totalVertices = 0;
    for (size_t i = 0; i < scene->meshes.count; ++i) {
      const ufbx_mesh* srcMesh = scene->meshes[i];
      if (srcMesh) totalVertices += static_cast<int>(srcMesh->num_indices);
    }

    if (totalVertices == 0) {
      if (scene != sourceScene) ufbx_free_scene(scene);
      ufbx_free_scene(sourceScene);
      cachedUfbxScene_ = nullptr;
      cachedUfbxPath_.clear();
      lastError_ = QStringLiteral("%1: no mesh data").arg(backendLabel);
      qWarning() << backendLabel << "loaded empty mesh:" << path;
      return nullptr;
    }

    detectTexturesFromUfbx(path, scene);
    detectGltfAnisotropy(path);
    QHash<const ufbx_material*, int> importedMaterialIndices;
    for (size_t materialIndex = 0;
         materialIndex < scene->materials.count &&
         materialIndex < importedPbrMaterials_.size(); ++materialIndex) {
      const ufbx_material* sourceMaterial = scene->materials[materialIndex];
      if (sourceMaterial) {
        importedMaterialIndices.insert(sourceMaterial,
                                       static_cast<int>(materialIndex));
      }
    }

    mesh->setVertexCount(totalVertices);
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");
    bool hasAnyTangents = false;
    bool hasAnyUv1 = false;
    for (size_t meshIndex = 0; meshIndex < scene->meshes.count; ++meshIndex) {
      const ufbx_mesh* sourceMesh = scene->meshes[meshIndex];
      hasAnyTangents = hasAnyTangents || (sourceMesh &&
          sourceMesh->vertex_tangent.exists);
      hasAnyUv1 = hasAnyUv1 || (sourceMesh &&
          sourceMesh->uv_sets.count > 1 &&
          sourceMesh->uv_sets[1].vertex_uv.exists);
    }
    auto uv1Attr = hasAnyUv1
        ? mesh->vertexAttributes().add<QVector2D>("uv1")
        : SharedPtr<MeshAttribute<QVector2D>>{};
    auto tangentAttr = hasAnyTangents
        ? mesh->vertexAttributes().add<QVector4D>("tangent")
        : SharedPtr<MeshAttribute<QVector4D>>{};
    auto colorAttr = mesh->vertexAttributes().add<QVector4D>("color");

    // ufbx exposes skinning weights per logical source vertex. Keep the
    // existing Mesh attribute contract used by PMD and retain up to eight
    // strongest influences per vertex across the primary and extra packed
    // attributes. Indices are mapped to the global Mesh::SkinBone palette.
    auto boneIndicesAttr = mesh->vertexAttributes().add<QVector4D>("boneIndices");
    auto boneWeightsAttr = mesh->vertexAttributes().add<QVector4D>("boneWeights");
    auto boneIndicesExtraAttr =
        mesh->vertexAttributes().add<QVector4D>("boneIndicesExtra");
    auto boneWeightsExtraAttr =
        mesh->vertexAttributes().add<QVector4D>("boneWeightsExtra");
    // Flattened ufbx meshes retain the source deformer method per vertex so
    // one DQ mesh cannot change the evaluation mode of a neighboring mesh.
    auto skinDQWeightAttr = mesh->vertexAttributes().add<float>("skinDQWeight");
    auto skinMethodAttr = mesh->vertexAttributes().add<float>("skinMethod");
    for (int i = 0; i < totalVertices; ++i) {
      (*boneIndicesAttr)[i] = QVector4D(-1.0f, -1.0f, -1.0f, -1.0f);
      (*boneWeightsAttr)[i] = QVector4D(0.0f, 0.0f, 0.0f, 0.0f);
      (*boneIndicesExtraAttr)[i] = QVector4D(-1.0f, -1.0f, -1.0f, -1.0f);
      (*boneWeightsExtraAttr)[i] = QVector4D(0.0f, 0.0f, 0.0f, 0.0f);
      (*skinDQWeightAttr)[i] = 0.0f;
      (*skinMethodAttr)[i] = 0.0f;
    }
    QVector<Mesh::BlendShape> blendShapes;
    QHash<QString, int> blendShapeIndices;
    const auto ensureBlendShape = [&](const QString& name,
                                      const float weight) {
      const QString normalizedName = name.isEmpty()
          ? QStringLiteral("BlendShape %1").arg(blendShapes.size() + 1)
          : name;
      const auto existing = blendShapeIndices.constFind(normalizedName);
      if (existing != blendShapeIndices.cend()) {
        blendShapes[existing.value()].weight = std::max(
            blendShapes[existing.value()].weight, weight);
        return existing.value();
      }
      Mesh::BlendShape shape;
      shape.name = normalizedName;
      shape.weight = weight;
      shape.positionOffsets.resize(totalVertices);
      shape.normalOffsets.resize(totalVertices);
      const int index = blendShapes.size();
      blendShapeIndices.insert(normalizedName, index);
      blendShapes.push_back(std::move(shape));
      return index;
    };

    auto toQMatrix = [](const ufbx_matrix& source) {
      QMatrix4x4 result;
      result.setColumn(0, QVector4D(source.m00, source.m10, source.m20, 0.0f));
      result.setColumn(1, QVector4D(source.m01, source.m11, source.m21, 0.0f));
      result.setColumn(2, QVector4D(source.m02, source.m12, source.m22, 0.0f));
      result.setColumn(3, QVector4D(source.m03, source.m13, source.m23, 1.0f));
      return result;
    };

    const auto toRowMajorTransform = [](const QMatrix4x4& matrix, float* out) {
      const float* data = matrix.constData();
      for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
          out[row * 4 + column] = data[column * 4 + row];
        }
      }
    };

    // Cameras and lights ride on their node, so walk the nodes instead of the
    // attribute tables: the node carries the name used for the layer and the
    // world matrix that places it. The scene here is the evaluated one when a
    // sample time was requested, so the reported placement follows the clip.
    for (size_t nodeIndex = 0; nodeIndex < scene->nodes.count; ++nodeIndex) {
      const ufbx_node* node = scene->nodes[nodeIndex];
      if (!node) continue;
      if (node->camera) {
        MeshImporter::ImportedCamera imported;
        imported.name = UniString::fromQString(
            ufbxStringToQString(node->name));
        toRowMajorTransform(toQMatrix(node->geometry_to_world),
                            imported.transform);
        imported.projection =
            node->camera->projection_mode == UFBX_PROJECTION_MODE_ORTHOGRAPHIC
                ? MeshImporter::ImportedCameraProjection::Orthographic
                : MeshImporter::ImportedCameraProjection::Perspective;
        imported.horizontalFovDegrees =
            static_cast<float>(node->camera->field_of_view_deg.x);
        imported.verticalFovDegrees =
            static_cast<float>(node->camera->field_of_view_deg.y);
        imported.orthographicWidth =
            static_cast<float>(node->camera->orthographic_size.x);
        imported.orthographicHeight =
            static_cast<float>(node->camera->orthographic_size.y);
        imported.nearPlane = static_cast<float>(node->camera->near_plane);
        imported.farPlane = static_cast<float>(node->camera->far_plane);
        importedCameras_.push_back(std::move(imported));
      }
      if (node->light) {
        MeshImporter::ImportedLight imported;
        imported.name = UniString::fromQString(
            ufbxStringToQString(node->name));
        toRowMajorTransform(toQMatrix(node->geometry_to_world),
                            imported.transform);
        switch (node->light->type) {
          case UFBX_LIGHT_DIRECTIONAL:
            imported.type = MeshImporter::ImportedLightType::Directional;
            break;
          case UFBX_LIGHT_SPOT:
            imported.type = MeshImporter::ImportedLightType::Spot;
            break;
          case UFBX_LIGHT_AREA:
            imported.type = MeshImporter::ImportedLightType::Area;
            break;
          case UFBX_LIGHT_VOLUME:
            imported.type = MeshImporter::ImportedLightType::Volume;
            break;
          case UFBX_LIGHT_POINT:
          default:
            imported.type = MeshImporter::ImportedLightType::Point;
            break;
        }
        imported.color[0] = static_cast<float>(node->light->color.x);
        imported.color[1] = static_cast<float>(node->light->color.y);
        imported.color[2] = static_cast<float>(node->light->color.z);
        imported.intensity = static_cast<float>(node->light->intensity);
        imported.innerConeDegrees =
            static_cast<float>(node->light->inner_angle);
        imported.outerConeDegrees =
            static_cast<float>(node->light->outer_angle);
        imported.castsShadows = node->light->cast_shadows;
        importedLights_.push_back(std::move(imported));
      }
    }

    QVector<Mesh::SkinBone> skinBones;
    QHash<const ufbx_skin_cluster*, int> boneClusterIndices;
    QHash<uint32_t, int> boneClusterElementIndices;
    QHash<const ufbx_node*, int> firstBoneNodeIndices;
    for (size_t i = 0; i < scene->skin_clusters.count; ++i) {
      const ufbx_skin_cluster* cluster = scene->skin_clusters[i];
      if (!cluster || !cluster->bone_node ||
          boneClusterIndices.contains(cluster)) continue;
      Mesh::SkinBone bone;
      bone.name = ufbxStringToQString(cluster->bone_node->name);
      bone.bindMatrix = toQMatrix(cluster->geometry_to_bone);
      bone.poseMatrix = toQMatrix(cluster->geometry_to_world);
      const int boneIndex = static_cast<int>(skinBones.size());
      boneClusterIndices.insert(cluster, boneIndex);
      boneClusterElementIndices.insert(cluster->element_id, boneIndex);
      if (!firstBoneNodeIndices.contains(cluster->bone_node)) {
        firstBoneNodeIndices.insert(cluster->bone_node, boneIndex);
      }
      skinBones.push_back(bone);
    }
    for (auto it = firstBoneNodeIndices.cbegin();
         it != firstBoneNodeIndices.cend(); ++it) {
      const ufbx_node* parent = it.key()->parent;
      while (parent) {
        auto parentIt = firstBoneNodeIndices.constFind(parent);
        if (parentIt != firstBoneNodeIndices.cend()) {
          skinBones[it.value()].parentIndex = parentIt.value();
          break;
        }
        parent = parent->parent;
      }
    }
    mesh->setSkinBones(skinBones);

    QVector<Mesh::SkinAnimationClip> animationClips;
    animationClips.reserve(static_cast<qsizetype>(scene->anim_stacks.count));
    for (size_t i = 0; i < scene->anim_stacks.count; ++i) {
      const ufbx_anim_stack* stack = scene->anim_stacks[i];
      if (!stack) continue;
      Mesh::SkinAnimationClip clip;
      clip.name = ufbxStringToQString(stack->name);
      clip.timeBegin = std::min(stack->time_begin, stack->time_end);
      clip.timeEnd = std::max(stack->time_begin, stack->time_end);
      animationClips.push_back(std::move(clip));
    }
    mesh->setSkinAnimationClips(animationClips);

    int vertexOffset = 0;
    int indexOutputOffset = 0;
    bool warnedNonLinearSkinning = false;
    bool warnedInfluenceTruncation = false;
    for (size_t i = 0; i < scene->meshes.count; ++i) {
      ufbx_mesh *srcMesh = scene->meshes[i];
      if (!srcMesh || srcMesh->num_indices == 0) continue;

      // The importer flattens all source meshes into one Mesh. Keep skin
      // weights in logical-vertex space until each face corner is expanded;
      // ufbx's vertex_indices maps the latter back to the former.
      QVector<QVector4D> sourceBoneIndices;
      QVector<QVector4D> sourceBoneWeights;
      QVector<QVector4D> sourceBoneIndicesExtra;
      QVector<QVector4D> sourceBoneWeightsExtra;
      QVector<float> sourceDQWeights;
      QVector<float> sourceSkinMethods;
      QVector<QVector<QVector3D>> sourceBlendPositionOffsets;
      QVector<QVector<QVector3D>> sourceBlendNormalOffsets;
      sourceBlendPositionOffsets.resize(blendShapes.size());
      sourceBlendNormalOffsets.resize(blendShapes.size());
      for (auto& offsets : sourceBlendPositionOffsets) {
        offsets.resize(static_cast<qsizetype>(srcMesh->vertices.count));
      }
      for (auto& offsets : sourceBlendNormalOffsets) {
        offsets.resize(static_cast<qsizetype>(srcMesh->vertices.count));
      }
      QVector<const ufbx_blend_shape*> collectedBlendShapes;
      for (size_t deformerIndex = 0;
           deformerIndex < srcMesh->blend_deformers.count;
           ++deformerIndex) {
        const ufbx_blend_deformer* deformer =
            srcMesh->blend_deformers[deformerIndex];
        if (!deformer) continue;
        for (size_t channelIndex = 0;
             channelIndex < deformer->channels.count; ++channelIndex) {
          const ufbx_blend_channel* channel = deformer->channels[channelIndex];
          if (!channel) continue;
          struct BlendShapeRef {
            const ufbx_blend_shape* shape = nullptr;
            float weight = 0.0f;
          };
          QVector<BlendShapeRef> shapes;
          if (channel->target_shape) {
            shapes.push_back({channel->target_shape,
                              static_cast<float>(channel->weight)});
          }
          for (size_t keyframeIndex = 0;
               keyframeIndex < channel->keyframes.count; ++keyframeIndex) {
            const ufbx_blend_keyframe& keyframe =
                channel->keyframes[keyframeIndex];
            if (keyframe.shape) {
              bool alreadyReferenced = false;
              for (const BlendShapeRef& existing : shapes) {
                if (existing.shape == keyframe.shape) {
                  alreadyReferenced = true;
                  break;
                }
              }
              if (alreadyReferenced) continue;
              shapes.push_back({keyframe.shape,
                                static_cast<float>(keyframe.effective_weight)});
            }
          }
          for (const BlendShapeRef& shapeRef : shapes) {
            const ufbx_blend_shape* shape = shapeRef.shape;
            if (!shape || !std::isfinite(shapeRef.weight) ||
                shapeRef.weight == 0.0f) continue;
            const int shapeIndex = ensureBlendShape(
                ufbxStringToQString(shape->name),
                shapeRef.weight);
            if (std::find(collectedBlendShapes.cbegin(),
                          collectedBlendShapes.cend(), shape) !=
                collectedBlendShapes.cend()) {
              continue;
            }
            collectedBlendShapes.push_back(shape);
            while (sourceBlendPositionOffsets.size() <= shapeIndex) {
              sourceBlendPositionOffsets.push_back(QVector<QVector3D>(
                  static_cast<qsizetype>(srcMesh->vertices.count)));
              sourceBlendNormalOffsets.push_back(QVector<QVector3D>(
                  static_cast<qsizetype>(srcMesh->vertices.count)));
            }
            for (size_t offsetIndex = 0;
                 offsetIndex < shape->num_offsets; ++offsetIndex) {
              if (offsetIndex >= shape->offset_vertices.count ||
                  offsetIndex >= shape->position_offsets.count) break;
              const size_t sourceVertex = shape->offset_vertices[offsetIndex];
              if (sourceVertex >= srcMesh->vertices.count) continue;
              const ufbx_vec3 offset = shape->position_offsets[offsetIndex];
              sourceBlendPositionOffsets[shapeIndex][
                  static_cast<qsizetype>(sourceVertex)] +=
                  QVector3D(offset.x, offset.y, offset.z);
              if (offsetIndex < shape->normal_offsets.count) {
                const ufbx_vec3 normalOffset = shape->normal_offsets[offsetIndex];
                sourceBlendNormalOffsets[shapeIndex][
                    static_cast<qsizetype>(sourceVertex)] +=
                    QVector3D(normalOffset.x, normalOffset.y, normalOffset.z);
              }
            }
          }
        }
      }
      while (sourceBlendPositionOffsets.size() < blendShapes.size()) {
        sourceBlendPositionOffsets.push_back(QVector<QVector3D>(
            static_cast<qsizetype>(srcMesh->vertices.count)));
        sourceBlendNormalOffsets.push_back(QVector<QVector3D>(
            static_cast<qsizetype>(srcMesh->vertices.count)));
      }
      if (srcMesh->skin_deformers.count > 0) {
        const size_t sourceVertexCount = srcMesh->vertices.count;
        sourceBoneIndices.resize(static_cast<qsizetype>(sourceVertexCount),
                                 QVector4D(-1.0f, -1.0f, -1.0f, -1.0f));
        sourceBoneWeights.resize(static_cast<qsizetype>(sourceVertexCount),
                                 QVector4D(0.0f, 0.0f, 0.0f, 0.0f));
        sourceBoneIndicesExtra.resize(static_cast<qsizetype>(sourceVertexCount),
                                      QVector4D(-1.0f, -1.0f, -1.0f, -1.0f));
        sourceBoneWeightsExtra.resize(static_cast<qsizetype>(sourceVertexCount),
                                      QVector4D(0.0f, 0.0f, 0.0f, 0.0f));
        sourceDQWeights.resize(static_cast<qsizetype>(sourceVertexCount), 0.0f);
        sourceSkinMethods.resize(static_cast<qsizetype>(sourceVertexCount), 0.0f);
        for (size_t deformerIndex = 0;
             deformerIndex < srcMesh->skin_deformers.count;
             ++deformerIndex) {
          const ufbx_skin_deformer* skin =
              srcMesh->skin_deformers[deformerIndex];
          if (skin &&
              (skin->skinning_method ==
                   UFBX_SKINNING_METHOD_DUAL_QUATERNION ||
               skin->skinning_method ==
                   UFBX_SKINNING_METHOD_BLENDED_DQ_LINEAR)) {
            if (!warnedNonLinearSkinning) {
              qWarning() << "[MeshImporter]" << backendLabel
                         << "uses non-linear skinning; preserving CPU deformer method";
              warnedNonLinearSkinning = true;
            }
            const auto detectedMethod =
                skin->skinning_method ==
                        UFBX_SKINNING_METHOD_BLENDED_DQ_LINEAR
                    ? Mesh::SkinningMethod::BlendedDualQuaternion
                    : Mesh::SkinningMethod::DualQuaternion;
            if (detectedMethod ==
                    Mesh::SkinningMethod::BlendedDualQuaternion ||
                importedSkinningMethod ==
                    Mesh::SkinningMethod::LinearBlend ||
                importedSkinningMethod == Mesh::SkinningMethod::Rigid) {
              importedSkinningMethod = detectedMethod;
            }
          } else if (skin && skin->skinning_method ==
                         UFBX_SKINNING_METHOD_RIGID &&
                     importedSkinningMethod ==
                         Mesh::SkinningMethod::LinearBlend) {
            importedSkinningMethod = Mesh::SkinningMethod::Rigid;
          }
          if (skin && skin->skinning_method ==
                         UFBX_SKINNING_METHOD_BLENDED_DQ_LINEAR) {
            for (size_t sourceVertex = 0;
                 sourceVertex < sourceVertexCount &&
                 sourceVertex < skin->vertices.count; ++sourceVertex) {
              const double dqWeight = static_cast<double>(
                  skin->vertices[sourceVertex].dq_weight);
              if (std::isfinite(dqWeight)) {
                const float clampedWeight = static_cast<float>(
                    std::clamp(dqWeight, 0.0, 1.0));
                sourceDQWeights[static_cast<qsizetype>(sourceVertex)] =
                    std::max(sourceDQWeights[static_cast<qsizetype>(sourceVertex)],
                             clampedWeight);
              }
            }
            for (size_t dqIndex = 0;
                 dqIndex < skin->num_dq_weights &&
                 dqIndex < skin->dq_vertices.count &&
                 dqIndex < skin->dq_weights.count; ++dqIndex) {
              const size_t sourceVertex = skin->dq_vertices[dqIndex];
              const double dqWeight =
                  static_cast<double>(skin->dq_weights[dqIndex]);
              if (sourceVertex < sourceVertexCount &&
                  std::isfinite(dqWeight)) {
                const float clampedWeight = static_cast<float>(
                    std::clamp(dqWeight, 0.0, 1.0));
                sourceDQWeights[static_cast<qsizetype>(sourceVertex)] =
                    std::max(sourceDQWeights[static_cast<qsizetype>(sourceVertex)],
                             clampedWeight);
              }
            }
          }
        }
        float meshSkinMethod = 0.0f;
        for (size_t deformerIndex = 0;
             deformerIndex < srcMesh->skin_deformers.count;
             ++deformerIndex) {
          const ufbx_skin_deformer* skin =
              srcMesh->skin_deformers[deformerIndex];
          if (!skin) continue;
          const float method =
              skin->skinning_method == UFBX_SKINNING_METHOD_BLENDED_DQ_LINEAR
                  ? 3.0f
                  : skin->skinning_method == UFBX_SKINNING_METHOD_DUAL_QUATERNION
                      ? 2.0f
                      : skin->skinning_method == UFBX_SKINNING_METHOD_RIGID
                          ? 1.0f : 0.0f;
          meshSkinMethod = std::max(meshSkinMethod, method);
        }
        std::fill(sourceSkinMethods.begin(), sourceSkinMethods.end(),
                  meshSkinMethod);
        for (size_t sourceVertex = 0;
             sourceVertex < sourceVertexCount;
             ++sourceVertex) {
          QVector<int> indices;
          QVector<float> weights;
          for (size_t deformerIndex = 0;
               deformerIndex < srcMesh->skin_deformers.count;
               ++deformerIndex) {
            const ufbx_skin_deformer* skin =
                srcMesh->skin_deformers[deformerIndex];
            if (!skin || sourceVertex >= skin->vertices.count) continue;
            const ufbx_skin_vertex vertex = skin->vertices[sourceVertex];
            for (size_t wi = 0; wi < vertex.num_weights; ++wi) {
              const size_t weightIndex = vertex.weight_begin + wi;
              if (weightIndex >= skin->weights.count) break;
              const ufbx_skin_weight influence = skin->weights[weightIndex];
              if (influence.cluster_index >= skin->clusters.count ||
                  !std::isfinite(static_cast<double>(influence.weight)) ||
                  influence.weight <= 0.0) continue;
              const ufbx_skin_cluster* cluster =
                  skin->clusters[influence.cluster_index];
              int boneIndex = -1;
              if (cluster) {
                const auto boneIt = boneClusterIndices.constFind(cluster);
                if (boneIt != boneClusterIndices.cend()) {
                  boneIndex = boneIt.value();
                } else {
                  const auto elementIt =
                      boneClusterElementIndices.constFind(cluster->element_id);
                  if (elementIt != boneClusterElementIndices.cend()) {
                    boneIndex = elementIt.value();
                  }
                }
              }
              if (boneIndex < 0) continue;
              const int existing = indices.indexOf(boneIndex);
              if (existing >= 0) {
                weights[existing] += static_cast<float>(influence.weight);
              } else {
                indices.push_back(boneIndex);
                weights.push_back(static_cast<float>(influence.weight));
              }
            }
          }
          // ufbx returns each deformer sorted by local influence strength;
          // preserve a compact deterministic eight-influence palette here.
          if (indices.size() > 8 && !warnedInfluenceTruncation) {
            qWarning() << "[MeshImporter]" << backendLabel
                       << "has vertices with more than eight skin influences;"
                       << "weakest influences will be truncated";
            warnedInfluenceTruncation = true;
          }
          while (indices.size() > 8) {
            int weakest = 0;
            for (int influence = 1; influence < weights.size(); ++influence) {
              if (weights[influence] < weights[weakest]) weakest = influence;
            }
            indices.removeAt(weakest);
            weights.removeAt(weakest);
          }
          const float totalWeight = std::accumulate(weights.cbegin(), weights.cend(), 0.0f);
          if (std::isfinite(totalWeight) && totalWeight > 0.0f) {
            QVector4D packedIndices(-1.0f, -1.0f, -1.0f, -1.0f);
            QVector4D packedWeights(0.0f, 0.0f, 0.0f, 0.0f);
            QVector4D packedIndicesExtra(-1.0f, -1.0f, -1.0f, -1.0f);
            QVector4D packedWeightsExtra(0.0f, 0.0f, 0.0f, 0.0f);
            for (int influence = 0; influence < indices.size(); ++influence) {
              if (influence < 4) {
                packedIndices[influence] = static_cast<float>(indices[influence]);
                packedWeights[influence] = weights[influence] / totalWeight;
              } else {
                packedIndicesExtra[influence - 4] =
                    static_cast<float>(indices[influence]);
                packedWeightsExtra[influence - 4] =
                    weights[influence] / totalWeight;
              }
            }
            sourceBoneIndices[static_cast<qsizetype>(sourceVertex)] = packedIndices;
            sourceBoneWeights[static_cast<qsizetype>(sourceVertex)] = packedWeights;
            sourceBoneIndicesExtra[static_cast<qsizetype>(sourceVertex)] =
                packedIndicesExtra;
            sourceBoneWeightsExtra[static_cast<qsizetype>(sourceVertex)] =
                packedWeightsExtra;
          }
        }
      }

      struct MaterialFaceGroup {
        int materialIndex = -1;
        int firstIndex = 0;
        int indexCount = 0;
      };
      QVector<uint32_t> orderedFaceIndices;
      orderedFaceIndices.reserve(static_cast<qsizetype>(srcMesh->num_faces));
      QVector<MaterialFaceGroup> materialFaceGroups;
      QVector<quint8> faceSeen(static_cast<qsizetype>(srcMesh->num_faces), 0);
      int groupIndexOffset = 0;
      for (size_t usageIndex = 0;
           usageIndex < srcMesh->material_part_usage_order.count;
           ++usageIndex) {
        const uint32_t partIndex = srcMesh->material_part_usage_order[usageIndex];
        if (partIndex >= srcMesh->material_parts.count) continue;
        const ufbx_mesh_part& part = srcMesh->material_parts[partIndex];
        const size_t groupFaceStart = orderedFaceIndices.size();
        for (size_t partFace = 0; partFace < part.face_indices.count; ++partFace) {
          const uint32_t faceIndex = part.face_indices[partFace];
          if (faceIndex >= srcMesh->num_faces || faceSeen[faceIndex]) continue;
          faceSeen[faceIndex] = 1;
          orderedFaceIndices.push_back(faceIndex);
        }
        const size_t groupFaceCount = orderedFaceIndices.size() - groupFaceStart;
        if (groupFaceCount == 0 || part.num_triangles == 0 ||
            importedPbrMaterials_.empty()) {
          continue;
        }
        int materialIndex = 0;
        if (part.index < srcMesh->materials.count) {
          const ufbx_material* sourceMaterial =
              srcMesh->materials[part.index];
          const auto importedIndex =
              importedMaterialIndices.constFind(sourceMaterial);
          if (importedIndex != importedMaterialIndices.cend()) {
            materialIndex = importedIndex.value();
          }
        }
        MaterialFaceGroup group;
        group.materialIndex = materialIndex;
        group.firstIndex = groupIndexOffset;
        group.indexCount = static_cast<int>(part.num_triangles * 3u);
        groupIndexOffset += group.indexCount;
        materialFaceGroups.push_back(group);
      }
      if (orderedFaceIndices.size() !=
          static_cast<qsizetype>(srcMesh->num_faces)) {
        orderedFaceIndices.clear();
        materialFaceGroups.clear();
        for (size_t faceIndex = 0; faceIndex < srcMesh->num_faces; ++faceIndex) {
          orderedFaceIndices.push_back(static_cast<uint32_t>(faceIndex));
        }
      }
      for (size_t orderedFace = 0;
           orderedFace < orderedFaceIndices.size(); ++orderedFace) {
        const size_t f = orderedFaceIndices[static_cast<qsizetype>(orderedFace)];
        ufbx_face face = srcMesh->faces[f];
        QVector<int> polyIndices;
        polyIndices.reserve((int)face.num_indices);

        for (size_t vi = 0; vi < face.num_indices; ++vi) {
          size_t idx = face.index_begin + vi;
          int outIdx = vertexOffset + (int)idx;

          if (idx < srcMesh->vertex_indices.count) {
            const size_t sourceIndex = srcMesh->vertex_indices[idx];
            if (!sourceBoneIndices.isEmpty() &&
                sourceIndex < static_cast<size_t>(sourceBoneIndices.size())) {
              (*boneIndicesAttr)[outIdx] =
                  sourceBoneIndices[static_cast<qsizetype>(sourceIndex)];
              (*boneWeightsAttr)[outIdx] =
                  sourceBoneWeights[static_cast<qsizetype>(sourceIndex)];
              (*boneIndicesExtraAttr)[outIdx] =
                  sourceBoneIndicesExtra[static_cast<qsizetype>(sourceIndex)];
              (*boneWeightsExtraAttr)[outIdx] =
                  sourceBoneWeightsExtra[static_cast<qsizetype>(sourceIndex)];
              if (sourceIndex < static_cast<size_t>(sourceDQWeights.size())) {
                (*skinDQWeightAttr)[outIdx] =
                    sourceDQWeights[static_cast<qsizetype>(sourceIndex)];
              }
              if (sourceIndex < static_cast<size_t>(sourceSkinMethods.size())) {
                (*skinMethodAttr)[outIdx] =
                    sourceSkinMethods[static_cast<qsizetype>(sourceIndex)];
              }
            }
            if (sourceIndex < srcMesh->vertices.count) {
              for (int shapeIndex = 0;
                   shapeIndex < blendShapes.size(); ++shapeIndex) {
                if (shapeIndex < sourceBlendPositionOffsets.size() &&
                    sourceIndex < static_cast<size_t>(
                        sourceBlendPositionOffsets[shapeIndex].size())) {
                  blendShapes[shapeIndex].positionOffsets[outIdx] =
                      sourceBlendPositionOffsets[shapeIndex][
                          static_cast<qsizetype>(sourceIndex)];
                  blendShapes[shapeIndex].normalOffsets[outIdx] =
                      sourceBlendNormalOffsets[shapeIndex][
                          static_cast<qsizetype>(sourceIndex)];
                }
              }
            }
          }

          ufbx_vec3 pos = ufbx_get_vertex_vec3(&srcMesh->vertex_position, idx);
          QVector3D position(pos.x, pos.y, pos.z);
          if (!std::isfinite(position.x()) ||
              !std::isfinite(position.y()) ||
              !std::isfinite(position.z())) {
            position = QVector3D(0, 0, 0);
          }
          (*posAttr)[outIdx] = position;

          ufbx_vec3 norm = ufbx_get_vertex_vec3(&srcMesh->vertex_normal, idx);
          QVector3D normal(norm.x, norm.y, norm.z);
          if (!std::isfinite(normal.x()) || !std::isfinite(normal.y()) ||
              !std::isfinite(normal.z()) ||
              normal.lengthSquared() <= 1.0e-12f) {
            normal = QVector3D(0, 1, 0);
          }
          (*normAttr)[outIdx] = normal;

          if (tangentAttr) {
            QVector3D tangent = QVector3D::crossProduct(
                QVector3D(0.0f, 1.0f, 0.0f), normal);
            if (tangent.lengthSquared() <= 1.0e-12f) {
              tangent = QVector3D::crossProduct(
                  QVector3D(1.0f, 0.0f, 0.0f), normal);
            }
            tangent.normalize();
            float handedness = 1.0f;
            if (srcMesh->vertex_tangent.exists) {
              const ufbx_vec3 sourceTangent = ufbx_get_vertex_vec3(
                  &srcMesh->vertex_tangent, idx);
              tangent = QVector3D(sourceTangent.x, sourceTangent.y,
                                  sourceTangent.z);
              if (srcMesh->vertex_bitangent.exists) {
                const ufbx_vec3 sourceBitangent = ufbx_get_vertex_vec3(
                    &srcMesh->vertex_bitangent, idx);
                const QVector3D bitangent(sourceBitangent.x,
                                          sourceBitangent.y,
                                          sourceBitangent.z);
                handedness = QVector3D::dotProduct(
                    QVector3D::crossProduct(normal, tangent), bitangent) < 0.0f
                    ? -1.0f : 1.0f;
              } else if (srcMesh->vertex_tangent.values_w.count > 0) {
                const uint32_t tangentIndex =
                    srcMesh->vertex_tangent.indices.data[idx];
                if (tangentIndex <
                    srcMesh->vertex_tangent.values_w.count) {
                  handedness = srcMesh->vertex_tangent.values_w.data[
                      tangentIndex] < 0.0 ? -1.0f : 1.0f;
                }
              }
              if (!std::isfinite(tangent.x()) ||
                  !std::isfinite(tangent.y()) ||
                  !std::isfinite(tangent.z()) ||
                  tangent.lengthSquared() <= 1.0e-12f) {
                tangent = QVector3D::crossProduct(
                    QVector3D(0.0f, 1.0f, 0.0f), normal);
                if (tangent.lengthSquared() <= 1.0e-12f) {
                  tangent = QVector3D::crossProduct(
                      QVector3D(1.0f, 0.0f, 0.0f), normal);
                }
                tangent.normalize();
              } else {
                tangent = (tangent - normal *
                    QVector3D::dotProduct(normal, tangent)).normalized();
              }
            }
            (*tangentAttr)[outIdx] = QVector4D(
                tangent, handedness);
          }

          if (srcMesh->vertex_uv.exists) {
            ufbx_vec2 uv = ufbx_get_vertex_vec2(&srcMesh->vertex_uv, idx);
            // FBX uses bottom-left UVs, while decoded image rows and our
            // Diligent texture consumers address the image from the top.
            // Normalize here once for the viewer, raster and RT paths.
            (*uvAttr)[outIdx] = QVector2D(
                uv.x, normalizeFbxUvOrigin ? 1.0 - uv.y : uv.y);
          }
          if (uv1Attr) {
            if (srcMesh->uv_sets.count > 1 &&
                srcMesh->uv_sets[1].vertex_uv.exists) {
              const ufbx_vertex_vec2& sourceUv1 =
                  srcMesh->uv_sets[1].vertex_uv;
              const ufbx_vec2 uv1 = ufbx_get_vertex_vec2(&sourceUv1, idx);
              (*uv1Attr)[outIdx] = QVector2D(
                  uv1.x, normalizeFbxUvOrigin ? 1.0 - uv1.y : uv1.y);
            } else if (srcMesh->vertex_uv.exists) {
              const ufbx_vec2 uv0 =
                  ufbx_get_vertex_vec2(&srcMesh->vertex_uv, idx);
              (*uv1Attr)[outIdx] = QVector2D(
                  uv0.x, normalizeFbxUvOrigin ? 1.0 - uv0.y : uv0.y);
            } else {
              (*uv1Attr)[outIdx] = QVector2D(0.0f, 0.0f);
            }
          }

          // Vertex colors (glTF often has these)
          if (srcMesh->vertex_color.exists) {
            ufbx_vec4 col = ufbx_get_vertex_vec4(&srcMesh->vertex_color, idx);
            (*colorAttr)[outIdx] = QVector4D(col.x, col.y, col.z, col.w);
          } else {
            (*colorAttr)[outIdx] = QVector4D(1.0f, 1.0f, 1.0f, 1.0f);
          }

          polyIndices.push_back(outIdx);
        }
        mesh->addPolygon(polyIndices);
      }
      for (const MaterialFaceGroup& group : materialFaceGroups) {
        mesh->addMaterialSlot(indexOutputOffset + group.firstIndex,
                              group.indexCount, group.materialIndex);
      }
      indexOutputOffset += static_cast<int>(srcMesh->num_triangles * 3u);
      vertexOffset += (int)srcMesh->num_indices;
    }

    mesh->setSkinningMethod(importedSkinningMethod);
    mesh->setBlendShapes(blendShapes);
    mesh->applyBlendShapes();
    if (scene != sourceScene) ufbx_free_scene(scene);
    if (sourceScene->anim_stacks.count == 0) {
      ufbx_free_scene(sourceScene);
      cachedUfbxScene_ = nullptr;
      cachedUfbxPath_.clear();
    }
    mesh->updateBounds();
    return mesh;
  }

  bool updateSkinPose(const QString& path, const double time,
                      const int clipIndex, Mesh& mesh) {
    lastError_.clear();
    const QString normalizedPath =
        QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!cachedUfbxScene_ || cachedUfbxPath_ != normalizedPath ||
        mesh.skinBones().isEmpty()) {
      lastError_ = QStringLiteral(
          "animated source scene is unavailable or does not match this mesh; reload the model");
      return false;
    }
    for (size_t meshIndex = 0;
         meshIndex < cachedUfbxScene_->meshes.count; ++meshIndex) {
      const ufbx_mesh* sourceMesh = cachedUfbxScene_->meshes[meshIndex];
      if (sourceMesh && sourceMesh->blend_deformers.count > 0) {
        lastError_ = QStringLiteral(
            "source uses blend shapes; full timed mesh evaluation is required");
        return false;
      }
    }

    const int requestedClip = std::max(0, clipIndex);
    const ufbx_anim_stack* stack = nullptr;
    const ufbx_anim_stack* lastValidStack = nullptr;
    int validClipIndex = 0;
    for (size_t stackIndex = 0;
         stackIndex < cachedUfbxScene_->anim_stacks.count; ++stackIndex) {
      const ufbx_anim_stack* candidate =
          cachedUfbxScene_->anim_stacks[stackIndex];
      if (!candidate) continue;
      lastValidStack = candidate;
      if (validClipIndex == requestedClip) {
        stack = candidate;
        break;
      }
      ++validClipIndex;
    }
    if (!stack) stack = lastValidStack;
    if (!stack || !stack->anim || !std::isfinite(time)) {
      lastError_ = QStringLiteral("animation clip or sample time is invalid");
      return false;
    }

    const double clipBegin = std::min(stack->time_begin, stack->time_end);
    const double clipEnd = std::max(stack->time_begin, stack->time_end);
    const double sampleTime = std::clamp(time, clipBegin, clipEnd);
    ufbx_evaluate_opts evaluateOpts = {};
    ufbx_error evaluateError;
    ufbx_scene* evaluatedScene = ufbx_evaluate_scene(
        cachedUfbxScene_, stack->anim, sampleTime, &evaluateOpts,
        &evaluateError);
    if (!evaluatedScene) {
      lastError_ = QStringLiteral("ufbx animation evaluation failed: %1")
          .arg(QString::fromUtf8(evaluateError.description.data));
      return false;
    }

    const auto toQMatrix = [](const ufbx_matrix& source) {
      QMatrix4x4 result;
      result.setColumn(0, QVector4D(source.m00, source.m10, source.m20, 0.0f));
      result.setColumn(1, QVector4D(source.m01, source.m11, source.m21, 0.0f));
      result.setColumn(2, QVector4D(source.m02, source.m12, source.m22, 0.0f));
      result.setColumn(3, QVector4D(source.m03, source.m13, source.m23, 1.0f));
      return result;
    };
    skinPoseScratch_.resize(mesh.skinBones().size());
    int poseIndex = 0;
    bool compatible = true;
    for (size_t clusterIndex = 0;
         clusterIndex < evaluatedScene->skin_clusters.count;
         ++clusterIndex) {
      const ufbx_skin_cluster* cluster =
          evaluatedScene->skin_clusters[clusterIndex];
      if (!cluster || !cluster->bone_node) continue;
      if (poseIndex >= mesh.skinBones().size() ||
          mesh.skinBones()[poseIndex].name !=
              ufbxStringToQString(cluster->bone_node->name)) {
        compatible = false;
        break;
      }
      skinPoseScratch_[poseIndex++] = toQMatrix(cluster->geometry_to_world);
    }
    compatible = compatible && poseIndex == mesh.skinBones().size();
    if (compatible && mesh.setSkinPoseMatrices(skinPoseScratch_)) {
      mesh.applyDeformers(skinPoseScratch_);
    } else {
      compatible = false;
    }
    ufbx_free_scene(evaluatedScene);
    if (!compatible) {
      lastError_ = QStringLiteral(
          "evaluated skin palette does not match the imported mesh");
    }
    return compatible;
  }

  SharedPtr<Mesh> loadWithTinyObj(const QString &path) {
    lastBackend_ = MeshImporter::Backend::TinyObj;
    lastError_.clear();
    lastBaseColorTexture_.clear();
    lastMetallicRoughnessTexture_.clear();
    lastNormalTexture_.clear();
    lastEmissionTexture_.clear();
    lastOcclusionTexture_.clear();
    lastOpacityTexture_.clear();
    lastClearcoatRoughnessTexture_.clear();
    importedPbrMaterials_.clear();
    tinyobj::ObjReaderConfig config;
    config.triangulate = false;

    tinyobj::ObjReader reader;
    const QByteArray pathUtf8 = path.toUtf8();
    if (!reader.ParseFromFile(pathUtf8.constData(), config)) {
      const auto &err = reader.Error();
      const auto &warn = reader.Warning();
      if (!warn.empty()) {
        qWarning() << "tinyobj warning:" << QString::fromUtf8(warn.data(), static_cast<int>(warn.size()));
      }
      if (!err.empty()) {
        lastError_ = QStringLiteral("tinyobj: %1")
                         .arg(QStringView{QString::fromUtf8(err.data(), static_cast<int>(err.size()))});
        qWarning() << "tinyobj failed to load:" << path << "-"
                   << QString::fromUtf8(err.data(), static_cast<int>(err.size()));
      } else {
        lastError_ = QStringLiteral("tinyobj: unknown error");
        qWarning() << "tinyobj failed to load:" << path;
      }
      return nullptr;
    }

    const auto &attrib = reader.GetAttrib();
    const auto &shapes = reader.GetShapes();
    if (shapes.empty()) {
      lastError_ = QStringLiteral("tinyobj: no shapes");
      qWarning() << "tinyobj loaded no shapes:" << path;
      return nullptr;
    }

    size_t totalVertices = 0;
    size_t totalPolygons = 0;
    for (const auto &shape : shapes) {
      totalVertices += shape.mesh.indices.size();
      totalPolygons += shape.mesh.num_face_vertices.size();
    }
    if (totalVertices == 0 || totalPolygons == 0) {
      lastError_ = QStringLiteral("tinyobj: empty geometry");
      qWarning() << "tinyobj loaded empty geometry:" << path;
      return nullptr;
    }

    auto mesh = makeShared<Mesh>();
    mesh->setVertexCount(static_cast<int>(totalVertices));
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");
    detectTexturesFromTinyObj(path, reader);

    struct MaterialFaceGroup {
      int materialIndex = 0;
      int firstIndex = 0;
      int indexCount = 0;
    };
    QVector<MaterialFaceGroup> materialFaceGroups;
    size_t vertexOffset = 0;
    int materialIndexOffset = 0;
    for (const auto &shape : shapes) {
      size_t indexOffset = 0;
      for (size_t face = 0; face < shape.mesh.num_face_vertices.size();
           ++face) {
        const int fv = shape.mesh.num_face_vertices[face];
        QVector<int> polyIndices;
        polyIndices.reserve(fv);

        for (int v = 0; v < fv; ++v) {
          const tinyobj::index_t idx =
              shape.mesh.indices[indexOffset + static_cast<size_t>(v)];
          const int outIdx = static_cast<int>(vertexOffset++);

          QVector3D position(0.0f, 0.0f, 0.0f);
          if (idx.vertex_index >= 0) {
            const size_t vi = static_cast<size_t>(idx.vertex_index) * 3;
            if (vi + 2 < attrib.vertices.size()) {
              position =
                  QVector3D(attrib.vertices[vi + 0], attrib.vertices[vi + 1],
                            attrib.vertices[vi + 2]);
            }
          }
          (*posAttr)[outIdx] = position;

          QVector3D normal(0.0f, 0.0f, 1.0f);
          if (idx.normal_index >= 0) {
            const size_t ni = static_cast<size_t>(idx.normal_index) * 3;
            if (ni + 2 < attrib.normals.size()) {
              normal = QVector3D(attrib.normals[ni + 0], attrib.normals[ni + 1],
                                 attrib.normals[ni + 2]);
            }
          }
          (*normAttr)[outIdx] = normal;

          QVector2D uv(0.0f, 0.0f);
          if (idx.texcoord_index >= 0) {
            const size_t ti = static_cast<size_t>(idx.texcoord_index) * 2;
            if (ti + 1 < attrib.texcoords.size()) {
              uv =
                  QVector2D(attrib.texcoords[ti + 0], attrib.texcoords[ti + 1]);
            }
          }
          (*uvAttr)[outIdx] = uv;

          polyIndices.push_back(outIdx);
        }

        mesh->addPolygon(polyIndices);
        const int faceIndexCount = std::max(fv - 2, 0) * 3;
        if (faceIndexCount > 0 && !importedPbrMaterials_.empty()) {
          const int sourceMaterialIndex =
              face < shape.mesh.material_ids.size()
                  ? shape.mesh.material_ids[face] : -1;
          const int materialIndex = sourceMaterialIndex >= 0 &&
                  static_cast<std::size_t>(sourceMaterialIndex) <
                      importedPbrMaterials_.size()
              ? sourceMaterialIndex : 0;
          if (!materialFaceGroups.isEmpty() &&
              materialFaceGroups.back().materialIndex == materialIndex &&
              materialFaceGroups.back().firstIndex +
                      materialFaceGroups.back().indexCount == materialIndexOffset) {
            materialFaceGroups.back().indexCount += faceIndexCount;
          } else {
            materialFaceGroups.push_back(
                {materialIndex, materialIndexOffset, faceIndexCount});
          }
          materialIndexOffset += faceIndexCount;
        }
        indexOffset += static_cast<size_t>(fv);
      }
    }

    for (const MaterialFaceGroup& group : materialFaceGroups) {
      mesh->addMaterialSlot(group.firstIndex, group.indexCount,
                            group.materialIndex);
    }

    mesh->updateBounds();
    return mesh;
  }

  SharedPtr<Mesh> loadPly(const QString &path) {
    lastBackend_ = MeshImporter::Backend::Ply;
    lastError_.clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      lastError_ = QStringLiteral("PLY: cannot open file");
      return nullptr;
    }
    const QByteArray bytes = file.readAll();
    const qsizetype headerEndPos = bytes.indexOf("end_header");
    if (headerEndPos < 0) {
      lastError_ = QStringLiteral("PLY: unsupported format or missing header");
      return nullptr;
    }
    qsizetype bodyStart = headerEndPos + 10;
    while (bodyStart < bytes.size() && (bytes[bodyStart] == '\r' || bytes[bodyStart] == '\n')) ++bodyStart;

    enum class PlyFormat { Unknown, Ascii, BinaryLittle, BinaryBig };
    struct PlyProperty {
      QString type;
      QString name;
      bool isList = false;
      QString countType;
      QString itemType;
    };
    struct PlyElement {
      QString name;
      int count = 0;
      QVector<PlyProperty> properties;
    };
    PlyFormat format = PlyFormat::Unknown;
    QVector<PlyElement> elements;
    const QStringList headerLines =
        QString::fromUtf8(bytes.left(headerEndPos)).split(QChar('\n'));
    for (const QString& rawLine : headerLines) {
      const QString line = rawLine.trimmed();
      if (line == QStringLiteral("ply") || line.isEmpty() || line.startsWith(QStringLiteral("comment"))) continue;
      if (line.startsWith(QStringLiteral("format ascii"))) { format = PlyFormat::Ascii; continue; }
      if (line.startsWith(QStringLiteral("format binary_little_endian"))) { format = PlyFormat::BinaryLittle; continue; }
      if (line.startsWith(QStringLiteral("format binary_big_endian"))) { format = PlyFormat::BinaryBig; continue; }
      if (line.startsWith(QStringLiteral("element "))) {
        PlyElement element;
        element.name = line.section(QChar(' '), 1, 1).toLower();
        element.count = line.section(QChar(' '), 2, 2).toInt();
        elements.push_back(element);
        continue;
      }
      if (line.startsWith(QStringLiteral("property ")) && !elements.isEmpty()) {
        const QStringList parts = line.split(QChar(' '), Qt::SkipEmptyParts);
        PlyProperty prop;
        if (parts.size() >= 5 && parts[1] == QStringLiteral("list")) {
          prop.isList = true;
          prop.countType = parts[2].toLower();
          prop.itemType = parts[3].toLower();
          prop.name = parts.mid(4).join(QChar(' ')).toLower();
        } else if (parts.size() >= 3) {
          prop.type = parts[1].toLower();
          prop.name = parts.mid(2).join(QChar(' ')).toLower();
        } else {
          continue;
        }
        elements.back().properties.push_back(prop);
      }
    }
    if (format == PlyFormat::Unknown) {
      lastError_ = QStringLiteral("PLY: unsupported format or missing header");
      return nullptr;
    }
    const PlyElement* vertexElement = nullptr;
    const PlyElement* faceElement = nullptr;
    for (const PlyElement& element : elements) {
      if (element.name == QStringLiteral("vertex")) vertexElement = &element;
      if (element.name == QStringLiteral("face")) faceElement = &element;
    }
    const int vertexCount = vertexElement ? vertexElement->count : 0;
    const int faceCount = faceElement ? faceElement->count : 0;
    if (vertexCount <= 0 || faceCount < 0) {
      lastError_ = QStringLiteral("PLY: no vertex data");
      return nullptr;
    }
    if (vertexCount > 2000000) {
      lastError_ = QStringLiteral("PLY: vertex count too large for minimal point-cloud import");
      return nullptr;
    }

    auto isColorName = [](const QString& name, QChar channel) {
      if (channel == QChar('r')) return name == QStringLiteral("red") || name == QStringLiteral("r") || name == QStringLiteral("diffuse_red");
      if (channel == QChar('g')) return name == QStringLiteral("green") || name == QStringLiteral("g") || name == QStringLiteral("diffuse_green");
      if (channel == QChar('b')) return name == QStringLiteral("blue") || name == QStringLiteral("b") || name == QStringLiteral("diffuse_blue");
      return name == QStringLiteral("alpha") || name == QStringLiteral("a") || name == QStringLiteral("diffuse_alpha");
    };
    if (!vertexElement) {
      lastError_ = QStringLiteral("PLY: no vertex data");
      return nullptr;
    }
    const QVector<PlyProperty>& vertexProps = vertexElement->properties;
    int colorRIndex = -1, colorGIndex = -1, colorBIndex = -1, colorAIndex = -1;
    int coordXIndex = -1, coordYIndex = -1, coordZIndex = -1;
    for (int i = 0; i < vertexProps.size(); ++i) {
      const QString& propName = vertexProps[i].name;
      if (vertexProps[i].isList) continue;
      if (coordXIndex < 0 && propName == QStringLiteral("x")) coordXIndex = i;
      else if (coordYIndex < 0 && propName == QStringLiteral("y")) coordYIndex = i;
      else if (coordZIndex < 0 && propName == QStringLiteral("z")) coordZIndex = i;
      if (isColorName(propName, QChar('r'))) colorRIndex = i;
      else if (isColorName(propName, QChar('g'))) colorGIndex = i;
      else if (isColorName(propName, QChar('b'))) colorBIndex = i;
      else if (isColorName(propName, QChar('a'))) colorAIndex = i;
    }
    if (coordXIndex < 0 || coordYIndex < 0 || coordZIndex < 0) {
      // Unnamed-but-ordered coordinates (x y z first) remain common.
      if (vertexProps.size() >= 3 && !vertexProps[0].isList &&
          !vertexProps[1].isList && !vertexProps[2].isList) {
        coordXIndex = 0; coordYIndex = 1; coordZIndex = 2;
      } else {
        lastError_ = QStringLiteral("PLY: no vertex coordinates");
        return nullptr;
      }
    }
    const bool hasVertexColor = colorRIndex >= 0 && colorGIndex >= 0 && colorBIndex >= 0;

    QVector<QVector3D> vertices;
    vertices.reserve(vertexCount);
    QVector<QVector4D> vertexColors;
    if (hasVertexColor) vertexColors.reserve(vertexCount);
    QVector<QVector<int>> faces;

    auto scalarByteSize = [](const QString& type) {
      if (type == QStringLiteral("char") || type == QStringLiteral("int8") ||
          type == QStringLiteral("uchar") || type == QStringLiteral("uint8")) return 1;
      if (type == QStringLiteral("short") || type == QStringLiteral("int16") ||
          type == QStringLiteral("ushort") || type == QStringLiteral("uint16")) return 2;
      if (type == QStringLiteral("int") || type == QStringLiteral("int32") ||
          type == QStringLiteral("uint") || type == QStringLiteral("uint32") ||
          type == QStringLiteral("float") || type == QStringLiteral("float32")) return 4;
      if (type == QStringLiteral("double") || type == QStringLiteral("float64") ||
          type == QStringLiteral("int64") || type == QStringLiteral("uint64")) return 8;
      return 0;
    };
    auto readScalar = [&](const char* data, const QString& type, bool bigEndian, double* outValue) {
      const int size = scalarByteSize(type);
      if (size <= 0 || !outValue) return false;
      std::uint64_t raw = 0;
      if (bigEndian) {
        for (int i = 0; i < size; ++i) raw = (raw << 8) | static_cast<unsigned char>(data[i]);
      } else {
        std::memcpy(&raw, data, static_cast<size_t>(size));
      }
      if (type == QStringLiteral("float") || type == QStringLiteral("float32")) {
        float v = 0.0f;
        std::uint32_t bits = static_cast<std::uint32_t>(raw);
        std::memcpy(&v, &bits, sizeof(v));
        *outValue = v;
      } else if (type == QStringLiteral("double") || type == QStringLiteral("float64")) {
        double v = 0.0;
        std::memcpy(&v, &raw, sizeof(v));
        *outValue = v;
      } else if (type == QStringLiteral("char") || type == QStringLiteral("int8")) {
        *outValue = static_cast<double>(static_cast<std::int8_t>(raw & 0xFF));
      } else if (type == QStringLiteral("uchar") || type == QStringLiteral("uint8")) {
        *outValue = static_cast<double>(raw & 0xFF);
      } else if (type == QStringLiteral("short") || type == QStringLiteral("int16")) {
        *outValue = static_cast<double>(static_cast<std::int16_t>(raw & 0xFFFF));
      } else if (type == QStringLiteral("ushort") || type == QStringLiteral("uint16")) {
        *outValue = static_cast<double>(raw & 0xFFFF);
      } else if (type == QStringLiteral("int") || type == QStringLiteral("int32")) {
        *outValue = static_cast<double>(static_cast<std::int32_t>(raw & 0xFFFFFFFF));
      } else if (type == QStringLiteral("uint") || type == QStringLiteral("uint32")) {
        *outValue = static_cast<double>(raw & 0xFFFFFFFF);
      } else if (type == QStringLiteral("int64")) {
        *outValue = static_cast<double>(static_cast<std::int64_t>(raw));
      } else if (type == QStringLiteral("uint64")) {
        *outValue = static_cast<double>(raw);
      } else {
        return false;
      }
      return true;
    };
    auto normalizeColor = [&](double raw, const QString& type) {
      if (type == QStringLiteral("uchar") || type == QStringLiteral("uint8")) {
        return static_cast<float>(std::clamp(raw / 255.0, 0.0, 1.0));
      }
      if (type == QStringLiteral("ushort") || type == QStringLiteral("uint16")) {
        return static_cast<float>(std::clamp(raw / 65535.0, 0.0, 1.0));
      }
      if (type == QStringLiteral("uint") || type == QStringLiteral("uint32") ||
          type == QStringLiteral("uint64")) {
        if (raw > 1.0) return static_cast<float>(std::clamp(raw / 4294967295.0, 0.0, 1.0));
        return static_cast<float>(std::clamp(raw, 0.0, 1.0));
      }
      if (type == QStringLiteral("char") || type == QStringLiteral("int8")) {
        return static_cast<float>(std::clamp((raw + 128.0) / 255.0, 0.0, 1.0));
      }
      if (type == QStringLiteral("short") || type == QStringLiteral("int16")) {
        return static_cast<float>(std::clamp((raw + 32768.0) / 65535.0, 0.0, 1.0));
      }
      if (type == QStringLiteral("int") || type == QStringLiteral("int32") ||
          type == QStringLiteral("int64")) {
        if (raw > 1.0) return static_cast<float>(std::clamp(raw / 2147483647.0, 0.0, 1.0));
        return static_cast<float>(std::clamp(raw, 0.0, 1.0));
      }
      return static_cast<float>(std::clamp(raw, 0.0, 1.0));
    };

    if (format == PlyFormat::Ascii) {
      const QStringList lines = QString::fromUtf8(bytes.mid(bodyStart)).split(
          QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::KeepEmptyParts);
      int lineIndex = 0;
      auto nextDataLine = [&](QString* outLine) {
        while (lineIndex < lines.size()) {
          const QString line = lines[lineIndex++].trimmed();
          if (line.isEmpty()) continue;
          *outLine = line;
          return true;
        }
        return false;
      };
      const auto asciiScalar = [](const QString& token, double* outValue) {
        bool ok = false;
        const double v = token.toDouble(&ok);
        if (ok && outValue) *outValue = v;
        return ok;
      };
      for (int i = 0; i < vertexCount; ++i) {
        QString row;
        if (!nextDataLine(&row)) { lastError_ = QStringLiteral("PLY: truncated vertex data"); return nullptr; }
        const QStringList fields = row.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (fields.size() < vertexProps.size()) { lastError_ = QStringLiteral("PLY: invalid vertex row"); return nullptr; }
        double x = 0.0, y = 0.0, z = 0.0;
        if (!asciiScalar(fields[coordXIndex], &x) || !asciiScalar(fields[coordYIndex], &y) ||
            !asciiScalar(fields[coordZIndex], &z) ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
          lastError_ = QStringLiteral("PLY: invalid vertex value");
          return nullptr;
        }
        vertices.push_back(QVector3D(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
        if (hasVertexColor) {
          auto colorComponent = [&](int propIndex, float fallback) {
            if (propIndex < 0 || propIndex >= fields.size()) return fallback;
            double raw = 0.0;
            if (!asciiScalar(fields[propIndex], &raw)) return fallback;
            // uchar (0-255) and float (0-1) encodings both exist in the wild.
            if (raw > 1.0) return std::clamp(static_cast<float>(raw / 255.0), 0.0f, 1.0f);
            return std::clamp(static_cast<float>(raw), 0.0f, 1.0f);
          };
          vertexColors.push_back(QVector4D(colorComponent(colorRIndex, 1.0f),
                                           colorComponent(colorGIndex, 1.0f),
                                           colorComponent(colorBIndex, 1.0f),
                                           colorComponent(colorAIndex, 1.0f)));
        }
      }
      if (faceCount > 0) {
        if (!faceElement || faceElement->properties.isEmpty() || !faceElement->properties[0].isList) {
          lastError_ = QStringLiteral("PLY: invalid face row");
          return nullptr;
        }
        for (int i = 0; i < faceCount; ++i) {
          QString row;
          if (!nextDataLine(&row)) { lastError_ = QStringLiteral("PLY: truncated face data"); return nullptr; }
          const QStringList fields = row.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
          if (fields.isEmpty()) { lastError_ = QStringLiteral("PLY: invalid face row"); return nullptr; }
          const int count = fields[0].toInt();
          if (count < 3 || fields.size() < count + 1) { lastError_ = QStringLiteral("PLY: invalid face row"); return nullptr; }
          QVector<int> face;
          for (int j = 0; j < count; ++j) {
            bool ok = false;
            const int index = fields[j + 1].toInt(&ok);
            if (!ok || index < 0 || index >= vertices.size()) { lastError_ = QStringLiteral("PLY: face index out of range"); return nullptr; }
            face.push_back(index);
          }
          faces.push_back(face);
        }
      }
    } else {
      const bool bigEndian = format == PlyFormat::BinaryBig;
      for (const PlyProperty& prop : vertexProps) {
        if (prop.isList) { lastError_ = QStringLiteral("PLY: list vertex properties are not supported"); return nullptr; }
        if (scalarByteSize(prop.type) <= 0) { lastError_ = QStringLiteral("PLY: unsupported vertex property type"); return nullptr; }
      }
      int vertexStride = 0;
      for (const PlyProperty& prop : vertexProps) vertexStride += scalarByteSize(prop.type);
      const char* body = bytes.constData() + bodyStart;
      qsizetype bodySize = bytes.size() - bodyStart;
      if (bodySize < static_cast<qsizetype>(vertexCount) * vertexStride) {
        lastError_ = QStringLiteral("PLY: truncated vertex data");
        return nullptr;
      }
      QVector<int> propOffsets(vertexProps.size(), 0);
      int offset = 0;
      for (int i = 0; i < vertexProps.size(); ++i) {
        propOffsets[i] = offset;
        offset += scalarByteSize(vertexProps[i].type);
      }
      for (int i = 0; i < vertexCount; ++i) {
        const char* row = body + static_cast<qsizetype>(i) * vertexStride;
        double x = 0.0, y = 0.0, z = 0.0;
        if (!readScalar(row + propOffsets[coordXIndex], vertexProps[coordXIndex].type, bigEndian, &x) ||
            !readScalar(row + propOffsets[coordYIndex], vertexProps[coordYIndex].type, bigEndian, &y) ||
            !readScalar(row + propOffsets[coordZIndex], vertexProps[coordZIndex].type, bigEndian, &z) ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
          lastError_ = QStringLiteral("PLY: invalid vertex value");
          return nullptr;
        }
        vertices.push_back(QVector3D(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
        if (hasVertexColor) {
          auto colorComponent = [&](int propIndex, float fallback) {
            if (propIndex < 0 || propIndex >= vertexProps.size()) return fallback;
            double raw = 0.0;
            if (!readScalar(row + propOffsets[propIndex], vertexProps[propIndex].type, bigEndian, &raw)) return fallback;
            return normalizeColor(raw, vertexProps[propIndex].type);
          };
          vertexColors.push_back(QVector4D(colorComponent(colorRIndex, 1.0f),
                                           colorComponent(colorGIndex, 1.0f),
                                           colorComponent(colorBIndex, 1.0f),
                                           colorComponent(colorAIndex, 1.0f)));
        }
      }
      qsizetype cursor = static_cast<qsizetype>(vertexCount) * vertexStride;
      if (faceCount > 0) {
        if (!faceElement || faceElement->properties.isEmpty() || !faceElement->properties[0].isList) {
          lastError_ = QStringLiteral("PLY: invalid face row");
          return nullptr;
        }
        const QString& countType = faceElement->properties[0].countType;
        const QString& itemType = faceElement->properties[0].itemType;
        const int countSize = scalarByteSize(countType);
        const int itemSize = scalarByteSize(itemType);
        if (countSize <= 0 || itemSize <= 0) { lastError_ = QStringLiteral("PLY: unsupported face list type"); return nullptr; }
        for (int i = 0; i < faceCount; ++i) {
          if (cursor + countSize > bodySize) { lastError_ = QStringLiteral("PLY: truncated face data"); return nullptr; }
          double countValue = 0.0;
          if (!readScalar(body + cursor, countType, bigEndian, &countValue)) {
            lastError_ = QStringLiteral("PLY: invalid face row");
            return nullptr;
          }
          cursor += countSize;
          const int count = static_cast<int>(countValue);
          if (count < 3 || cursor + static_cast<qsizetype>(count) * itemSize > bodySize) {
            lastError_ = QStringLiteral("PLY: invalid face row");
            return nullptr;
          }
          QVector<int> face;
          for (int j = 0; j < count; ++j) {
            double indexValue = 0.0;
            if (!readScalar(body + cursor, itemType, bigEndian, &indexValue)) {
              lastError_ = QStringLiteral("PLY: invalid face row");
              return nullptr;
            }
            cursor += itemSize;
            const int index = static_cast<int>(indexValue);
            if (indexValue < 0 || index >= vertices.size()) { lastError_ = QStringLiteral("PLY: face index out of range"); return nullptr; }
            face.push_back(index);
          }
          faces.push_back(face);
        }
      }
    }
    if (vertices.isEmpty()) { lastError_ = QStringLiteral("PLY: no mesh data"); return nullptr; }
    if (faces.isEmpty() && vertices.size() > kPointCloudBudget) {
      const int before = vertices.size();
      decimatePointCloud(vertices, vertexColors, kPointCloudBudget);
      qInfo() << "PLY point cloud decimated:" << before << "->" << vertices.size();
    }
    auto mesh = makeShared<Mesh>();
    mesh->setVertexCount(vertices.size());
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");
    auto colorAttr = mesh->vertexAttributes().add<QVector4D>("color");
    for (int i = 0; i < vertices.size(); ++i) {
      (*posAttr)[i] = vertices[i];
      (*normAttr)[i] = QVector3D(0.0f, 0.0f, 0.0f);
      (*uvAttr)[i] = QVector2D(0.0f, 0.0f);
      (*colorAttr)[i] = hasVertexColor ? vertexColors[i] : QVector4D(1.0f, 1.0f, 1.0f, 1.0f);
    }
    for (const QVector<int>& face : faces) mesh->addPolygon(face);
    if (!faces.isEmpty()) {
      // PLY carries no normals of its own here; derive smooth normals so the
      // mesh lights correctly instead of rendering with zero normals.
      mesh->computeVertexNormals();
    }
    mesh->updateBounds();
    return mesh;
  }

  // Minimal uncompressed LAS reader (LAS 1.0-1.4 point formats 0-8).
  // Only XYZ, intensity, and RGB are consumed; VLRs, waveform, and extra
  // bytes are skipped. Compressed LAZ requires an external decoder and is
  // rejected with a clear message.
  SharedPtr<Mesh> loadLas(const QString &path) {
    lastBackend_ = MeshImporter::Backend::Las;
    lastError_.clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      lastError_ = QStringLiteral("LAS: cannot open file");
      return nullptr;
    }
    const QByteArray bytes = file.readAll();
    if (bytes.size() < 227 || memcmp(bytes.constData(), "LASF", 4) != 0) {
      if (bytes.size() >= 4 && memcmp(bytes.constData(), "LASF", 4) == 0) {
        lastError_ = QStringLiteral("LAS: truncated header");
      } else {
        lastError_ = QStringLiteral("LAS: not a LAS file (LAZ compression is not supported)");
      }
      return nullptr;
    }
    auto readU8 = [&](qsizetype offset) {
      return static_cast<unsigned char>(bytes[offset]);
    };
    auto readU16 = [&](qsizetype offset) {
      std::uint16_t v = 0;
      std::memcpy(&v, bytes.constData() + offset, sizeof(v));
      return v;
    };
    auto readU32 = [&](qsizetype offset) {
      std::uint32_t v = 0;
      std::memcpy(&v, bytes.constData() + offset, sizeof(v));
      return v;
    };
    auto readU64 = [&](qsizetype offset) {
      std::uint64_t v = 0;
      std::memcpy(&v, bytes.constData() + offset, sizeof(v));
      return v;
    };
    auto readI32 = [&](qsizetype offset) {
      std::int32_t v = 0;
      std::memcpy(&v, bytes.constData() + offset, sizeof(v));
      return v;
    };
    auto readF64 = [&](qsizetype offset) {
      double v = 0.0;
      std::memcpy(&v, bytes.constData() + offset, sizeof(v));
      return v;
    };
    const unsigned versionMajor = readU8(24);
    const unsigned versionMinor = readU8(25);
    if (versionMajor != 1 || versionMinor > 4) {
      lastError_ = QStringLiteral("LAS: unsupported version");
      return nullptr;
    }
    const qsizetype headerSize = readU16(94);
    const qsizetype pointOffset = readU32(96);
    const unsigned pointFormat = readU8(104);
    const qsizetype recordLength = readU16(105);
    std::uint64_t pointCount = readU32(107);
    if (pointCount == 0 && headerSize >= 375) {
      pointCount = readU64(247);
    }
    if (pointCount == 0 || pointCount > 2000000) {
      lastError_ = pointCount == 0
          ? QStringLiteral("LAS: no point data")
          : QStringLiteral("LAS: point count too large for minimal import");
      return nullptr;
    }
    // RGB offset within the record, or -1 when the format carries no color.
    qsizetype rgbOffset = -1;
    qsizetype minRecordLength = 0;
    switch (pointFormat) {
      case 0: minRecordLength = 20; break;
      case 1: minRecordLength = 28; break;
      case 2: minRecordLength = 26; rgbOffset = 20; break;
      case 3: minRecordLength = 34; rgbOffset = 20; break;
      case 4: minRecordLength = 57; break;
      case 5: minRecordLength = 63; rgbOffset = 20; break;
      case 6: minRecordLength = 30; break;
      case 7: minRecordLength = 36; rgbOffset = 30; break;
      case 8: minRecordLength = 38; rgbOffset = 30; break;
      default:
        lastError_ = QStringLiteral("LAS: unsupported point format (waveform formats are not supported)");
        return nullptr;
    }
    if (recordLength < minRecordLength) {
      lastError_ = QStringLiteral("LAS: invalid point record length");
      return nullptr;
    }
    const double scaleX = readF64(131);
    const double scaleY = readF64(139);
    const double scaleZ = readF64(147);
    const double offsetX = readF64(155);
    const double offsetY = readF64(163);
    const double offsetZ = readF64(171);
    if (!(scaleX > 0.0) || !(scaleY > 0.0) || !(scaleZ > 0.0) ||
        !std::isfinite(offsetX) || !std::isfinite(offsetY) || !std::isfinite(offsetZ)) {
      lastError_ = QStringLiteral("LAS: invalid scale or offset");
      return nullptr;
    }
    if (pointOffset < 0 || pointOffset + static_cast<qsizetype>(pointCount) * recordLength > bytes.size()) {
      lastError_ = QStringLiteral("LAS: truncated point data");
      return nullptr;
    }
    QVector<QVector3D> vertices;
    vertices.reserve(static_cast<int>(pointCount));
    QVector<QVector4D> vertexColors;
    vertexColors.reserve(static_cast<int>(pointCount));
    const bool hasRgb = rgbOffset >= 0;
    for (std::uint64_t i = 0; i < pointCount; ++i) {
      const char* record = bytes.constData() + pointOffset + static_cast<qsizetype>(i) * recordLength;
      std::int32_t rawX = 0, rawY = 0, rawZ = 0;
      std::memcpy(&rawX, record, sizeof(rawX));
      std::memcpy(&rawY, record + 4, sizeof(rawY));
      std::memcpy(&rawZ, record + 8, sizeof(rawZ));
      const double x = rawX * scaleX + offsetX;
      const double y = rawY * scaleY + offsetY;
      const double z = rawZ * scaleZ + offsetZ;
      if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
        lastError_ = QStringLiteral("LAS: invalid point value");
        return nullptr;
      }
      vertices.push_back(QVector3D(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
      if (hasRgb) {
        std::uint16_t r = 0, g = 0, b = 0;
        std::memcpy(&r, record + rgbOffset, sizeof(r));
        std::memcpy(&g, record + rgbOffset + 2, sizeof(g));
        std::memcpy(&b, record + rgbOffset + 4, sizeof(b));
        vertexColors.push_back(QVector4D(r / 65535.0f, g / 65535.0f, b / 65535.0f, 1.0f));
      } else {
        std::uint16_t intensity = 0;
        std::memcpy(&intensity, record + 12, sizeof(intensity));
        const float gray = intensity / 65535.0f;
        vertexColors.push_back(QVector4D(gray, gray, gray, 1.0f));
      }
    }
    if (vertices.size() > kPointCloudBudget) {
      const int before = vertices.size();
      decimatePointCloud(vertices, vertexColors, kPointCloudBudget);
      qInfo() << "LAS point cloud decimated:" << before << "->" << vertices.size();
    }
    auto mesh = makeShared<Mesh>();
    mesh->setVertexCount(vertices.size());
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");
    auto colorAttr = mesh->vertexAttributes().add<QVector4D>("color");
    for (int i = 0; i < vertices.size(); ++i) {
      (*posAttr)[i] = vertices[i];
      (*normAttr)[i] = QVector3D(0.0f, 0.0f, 0.0f);
      (*uvAttr)[i] = QVector2D(0.0f, 0.0f);
      (*colorAttr)[i] = vertexColors[i];
    }
    mesh->updateBounds();
    return mesh;
  }

  SharedPtr<Mesh> loadStl(const QString &path) {
    lastBackend_ = MeshImporter::Backend::Stl;
    lastError_.clear();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      lastError_ = QStringLiteral("STL: cannot open file");
      return nullptr;
    }
    const QByteArray bytes = file.readAll();
    QVector<QVector3D> vertices;
    if (bytes.size() >= 84) {
      quint32 triangleCount = 0;
      std::memcpy(&triangleCount, bytes.constData() + 80, sizeof(triangleCount));
      const qsizetype expected = 84 + static_cast<qsizetype>(triangleCount) * 50;
      if (expected == bytes.size() && triangleCount > 0) {
        vertices.reserve(static_cast<int>(triangleCount) * 3);
        for (quint32 i = 0; i < triangleCount; ++i) {
          const char* triangle = bytes.constData() + 84 + static_cast<qsizetype>(i) * 50;
          for (int vertex = 0; vertex < 3; ++vertex) {
            float values[3]{};
            std::memcpy(values, triangle + 12 + vertex * 12, sizeof(values));
            vertices.push_back(QVector3D(values[0], values[1], values[2]));
          }
        }
      }
    }
    if (vertices.isEmpty()) {
      const QString text = QString::fromUtf8(bytes);
      const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
      for (const QString& line : lines) {
        const QStringList fields = line.trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (fields.size() == 4 && fields.front().compare(QStringLiteral("vertex"), Qt::CaseInsensitive) == 0) {
          bool okX = false, okY = false, okZ = false;
          const float x = fields[1].toFloat(&okX);
          const float y = fields[2].toFloat(&okY);
          const float z = fields[3].toFloat(&okZ);
          if (okX && okY && okZ) vertices.push_back(QVector3D(x, y, z));
        }
      }
    }
    if (vertices.isEmpty() || vertices.size() % 3 != 0) {
      lastError_ = QStringLiteral("STL: no complete triangle data");
      return nullptr;
    }
    auto mesh = makeShared<Mesh>();
    mesh->setVertexCount(vertices.size());
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");
    auto colorAttr = mesh->vertexAttributes().add<QVector4D>("color");
    for (int i = 0; i < vertices.size(); i += 3) {
      const QVector3D normal = QVector3D::crossProduct(vertices[i + 1] - vertices[i], vertices[i + 2] - vertices[i]).normalized();
      for (int j = 0; j < 3; ++j) {
        (*posAttr)[i + j] = vertices[i + j];
        (*normAttr)[i + j] = normal;
        (*uvAttr)[i + j] = QVector2D(0.0f, 0.0f);
        (*colorAttr)[i + j] = QVector4D(1.0f, 1.0f, 1.0f, 1.0f);
      }
      mesh->addPolygon({i, i + 1, i + 2});
    }
    mesh->updateBounds();
    return mesh;
  }

  static QVector3D parseUsdVec3fTuple(QStringView tupleText, bool* okOut = nullptr)
  {
    const QStringList parts =
        tupleText.toString().split(QChar(','), Qt::SkipEmptyParts);
    if (parts.size() != 3) {
      if (okOut) {
        *okOut = false;
      }
      return {};
    }

    bool okX = false;
    bool okY = false;
    bool okZ = false;
    const float x = parts[0].trimmed().toFloat(&okX);
    const float y = parts[1].trimmed().toFloat(&okY);
    const float z = parts[2].trimmed().toFloat(&okZ);
    const bool ok = okX && okY && okZ;
    if (okOut) {
      *okOut = ok;
    }
    return ok ? QVector3D(x, y, z) : QVector3D{};
  }

  static QVector<QVector3D> parseUsdVec3fArray(const QString& text,
                                               bool* okOut = nullptr)
  {
    QVector<QVector3D> result;
    const QRegularExpression tupleRegex(
        QStringLiteral(R"(\(\s*([^()]+?)\s*\))"));
    auto it = tupleRegex.globalMatch(text);
    while (it.hasNext()) {
      const auto match = it.next();
      bool tupleOk = false;
      const QVector3D value =
          parseUsdVec3fTuple(match.capturedView(1), &tupleOk);
      if (!tupleOk) {
        if (okOut) {
          *okOut = false;
        }
        return {};
      }
      result.push_back(value);
    }
    if (okOut) {
      *okOut = !result.isEmpty();
    }
    return result;
  }

  static QVector2D parseUsdVec2fTuple(QStringView tupleText, bool* okOut = nullptr)
  {
    const QStringList parts =
        tupleText.toString().split(QChar(','), Qt::SkipEmptyParts);
    if (parts.size() != 2) {
      if (okOut) {
        *okOut = false;
      }
      return {};
    }

    bool okX = false;
    bool okY = false;
    const float x = parts[0].trimmed().toFloat(&okX);
    const float y = parts[1].trimmed().toFloat(&okY);
    const bool ok = okX && okY;
    if (okOut) {
      *okOut = ok;
    }
    return ok ? QVector2D(x, y) : QVector2D{};
  }

  static QVector<QVector2D> parseUsdVec2fArray(const QString& text,
                                               bool* okOut = nullptr)
  {
    QVector<QVector2D> result;
    const QRegularExpression tupleRegex(
        QStringLiteral(R"(\(\s*([^()]+?)\s*\))"));
    auto it = tupleRegex.globalMatch(text);
    while (it.hasNext()) {
      const auto match = it.next();
      bool tupleOk = false;
      const QVector2D value =
          parseUsdVec2fTuple(match.capturedView(1), &tupleOk);
      if (!tupleOk) {
        if (okOut) {
          *okOut = false;
        }
        return {};
      }
      result.push_back(value);
    }
    if (okOut) {
      *okOut = !result.isEmpty();
    }
    return result;
  }

  static QVector<int> parseUsdIntArray(const QString& text, bool* okOut = nullptr)
  {
    QVector<int> result;
    const QStringList parts =
        text.split(QRegularExpression(QStringLiteral(R"([\s,]+)")),
                   Qt::SkipEmptyParts);
    result.reserve(parts.size());
    for (const QString& part : parts) {
      bool valueOk = false;
      const int value = part.trimmed().toInt(&valueOk);
      if (!valueOk) {
        if (okOut) {
          *okOut = false;
        }
        return {};
      }
      result.push_back(value);
    }
    if (okOut) {
      *okOut = !result.isEmpty();
    }
    return result;
  }

  static QVector3D computePolygonNormal(const QVector<QVector3D>& polygonPositions)
  {
    if (polygonPositions.size() < 3) {
      return QVector3D(0.0f, 0.0f, 1.0f);
    }

    QVector3D normal(0.0f, 0.0f, 0.0f);
    const QVector3D origin = polygonPositions[0];
    for (int i = 1; i + 1 < polygonPositions.size(); ++i) {
      const QVector3D a = polygonPositions[i] - origin;
      const QVector3D b = polygonPositions[i + 1] - origin;
      normal += QVector3D::crossProduct(a, b);
    }

    if (normal.lengthSquared() <= 1e-12f) {
      return QVector3D(0.0f, 0.0f, 1.0f);
    }
    return normal.normalized();
  }

  SharedPtr<Mesh> loadWithUsda(const QString& path) {
    lastBackend_ = MeshImporter::Backend::Usda;
    lastError_.clear();
    lastBaseColorTexture_.clear();
    lastMetallicRoughnessTexture_.clear();
    lastNormalTexture_.clear();
    lastEmissionTexture_.clear();
    lastOcclusionTexture_.clear();
    lastOpacityTexture_.clear();
    lastClearcoatRoughnessTexture_.clear();

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
      lastError_ = QStringLiteral("usda: failed to open file");
      return nullptr;
    }

    const QString text = QString::fromUtf8(file.readAll());
    if (!text.contains(QStringLiteral("#usda"))) {
      lastError_ = QStringLiteral("usda: missing #usda header");
      return nullptr;
    }

    const QRegularExpression meshBlockRegex(
        QStringLiteral(R"(def\s+Mesh\s+"[^"]+"\s*\{([\s\S]*?)\n\})"));
    const auto meshBlockMatch = meshBlockRegex.match(text);
    if (!meshBlockMatch.hasMatch()) {
      lastError_ = QStringLiteral("usda: no Mesh prim found");
      return nullptr;
    }

    const QString meshBlock = meshBlockMatch.captured(1);
    const QRegularExpression pointsRegex(
        QStringLiteral(R"(point3f\[\]\s+points\s*=\s*\[([\s\S]*?)\])"));
    const QRegularExpression faceCountsRegex(
        QStringLiteral(R"(int\[\]\s+faceVertexCounts\s*=\s*\[([\s\S]*?)\])"));
    const QRegularExpression faceIndicesRegex(
        QStringLiteral(R"(int\[\]\s+faceVertexIndices\s*=\s*\[([\s\S]*?)\])"));
    const QRegularExpression normalsRegex(
        QStringLiteral(R"(normal3f\[\]\s+normals\s*=\s*\[([\s\S]*?)\])"));
    const QRegularExpression normalInterpolationRegex(
        QStringLiteral("uniform\\s+token\\s+normals:interpolation\\s*=\\s*\"([^\"]+)\""));
    const QRegularExpression stRegex(
        QStringLiteral(R"((?:texCoord2f|float2)\[\]\s+primvars:st\s*=\s*\[([\s\S]*?)\])"));
    const QRegularExpression stInterpolationRegex(
        QStringLiteral("uniform\\s+token\\s+primvars:st:interpolation\\s*=\\s*\"([^\"]+)\""));

    const auto pointsMatch = pointsRegex.match(meshBlock);
    const auto faceCountsMatch = faceCountsRegex.match(meshBlock);
    const auto faceIndicesMatch = faceIndicesRegex.match(meshBlock);
    if (!pointsMatch.hasMatch() || !faceCountsMatch.hasMatch() ||
        !faceIndicesMatch.hasMatch()) {
      lastError_ = QStringLiteral(
          "usda: Mesh prim is missing points or face topology arrays");
      return nullptr;
    }

    bool pointsOk = false;
    bool countsOk = false;
    bool indicesOk = false;
    const QVector<QVector3D> positions =
        parseUsdVec3fArray(pointsMatch.captured(1), &pointsOk);
    const QVector<int> faceCounts =
        parseUsdIntArray(faceCountsMatch.captured(1), &countsOk);
    const QVector<int> faceIndices =
        parseUsdIntArray(faceIndicesMatch.captured(1), &indicesOk);
    if (!pointsOk || !countsOk || !indicesOk || positions.isEmpty() ||
        faceCounts.isEmpty() || faceIndices.isEmpty()) {
      lastError_ = QStringLiteral("usda: failed to parse mesh arrays");
      return nullptr;
    }

    QVector<QVector3D> importedNormals;
    QVector<QVector2D> importedUvs;
    QString normalsInterpolation;
    QString stInterpolation;

    const auto normalsMatch = normalsRegex.match(meshBlock);
    if (normalsMatch.hasMatch()) {
      bool normalsOk = false;
      importedNormals = parseUsdVec3fArray(normalsMatch.captured(1), &normalsOk);
      if (!normalsOk) {
        lastError_ = QStringLiteral("usda: failed to parse normals");
        return nullptr;
      }
      const auto interpolationMatch = normalInterpolationRegex.match(meshBlock);
      normalsInterpolation = interpolationMatch.hasMatch()
                                 ? interpolationMatch.captured(1).trimmed()
                                 : QStringLiteral("vertex");
    }

    const auto stMatch = stRegex.match(meshBlock);
    if (stMatch.hasMatch()) {
      bool stOk = false;
      importedUvs = parseUsdVec2fArray(stMatch.captured(1), &stOk);
      if (!stOk) {
        lastError_ = QStringLiteral("usda: failed to parse primvars:st");
        return nullptr;
      }
      const auto interpolationMatch = stInterpolationRegex.match(meshBlock);
      stInterpolation = interpolationMatch.hasMatch()
                            ? interpolationMatch.captured(1).trimmed()
                            : QStringLiteral("vertex");
    }

    int expectedIndexCount = 0;
    for (int count : faceCounts) {
      if (count < 3) {
        lastError_ = QStringLiteral(
            "usda: faceVertexCounts contains a face with fewer than 3 vertices");
        return nullptr;
      }
      expectedIndexCount += count;
    }
    if (expectedIndexCount != faceIndices.size()) {
      lastError_ = QStringLiteral("usda: face topology array lengths do not match");
      return nullptr;
    }

    const bool normalsArePerVertex =
        !importedNormals.isEmpty() &&
        importedNormals.size() == positions.size() &&
        (normalsInterpolation.isEmpty() ||
         normalsInterpolation == QStringLiteral("vertex") ||
         normalsInterpolation == QStringLiteral("varying"));
    const bool normalsAreFaceVarying =
        !importedNormals.isEmpty() &&
        importedNormals.size() == faceIndices.size() &&
        normalsInterpolation == QStringLiteral("faceVarying");
    const bool uvsArePerVertex =
        !importedUvs.isEmpty() &&
        importedUvs.size() == positions.size() &&
        (stInterpolation.isEmpty() || stInterpolation == QStringLiteral("vertex") ||
         stInterpolation == QStringLiteral("varying"));
    const bool uvsAreFaceVarying =
        !importedUvs.isEmpty() &&
        importedUvs.size() == faceIndices.size() &&
        stInterpolation == QStringLiteral("faceVarying");
    const bool needsFaceVaryingExpansion =
        normalsAreFaceVarying || uvsAreFaceVarying;

    auto mesh = makeShared<Mesh>();
    const int meshVertexCount = needsFaceVaryingExpansion
                                    ? faceIndices.size()
                                    : positions.size();
    mesh->setVertexCount(meshVertexCount);
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    SharedPtr<MeshAttribute<QVector2D>> uvAttr;
    if (uvsArePerVertex || uvsAreFaceVarying) {
      uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");
    }

    const bool shouldGenerateNormals =
        (!normalsArePerVertex && !normalsAreFaceVarying);
    int indexOffset = 0;
    for (int faceVertexCount : faceCounts) {
      QVector<int> polygon;
      QVector<QVector3D> polygonPositions;
      polygon.reserve(faceVertexCount);
      polygonPositions.reserve(faceVertexCount);

      for (int i = 0; i < faceVertexCount; ++i) {
        const int sourceVertexIndex = faceIndices[indexOffset];
        if (sourceVertexIndex < 0 || sourceVertexIndex >= positions.size()) {
          lastError_ = QStringLiteral(
              "usda: faceVertexIndices contains an out-of-range vertex index");
          return nullptr;
        }

        const int meshVertexIndex =
            needsFaceVaryingExpansion ? indexOffset : sourceVertexIndex;
        polygon.push_back(meshVertexIndex);
        polygonPositions.push_back(positions[sourceVertexIndex]);
        (*posAttr)[meshVertexIndex] = positions[sourceVertexIndex];

        if (normalsArePerVertex) {
          (*normAttr)[meshVertexIndex] = importedNormals[sourceVertexIndex];
        } else if (normalsAreFaceVarying) {
          (*normAttr)[meshVertexIndex] = importedNormals[indexOffset];
        } else {
          (*normAttr)[meshVertexIndex] = QVector3D(0.0f, 0.0f, 0.0f);
        }

        if (uvAttr) {
          if (uvsArePerVertex) {
            (*uvAttr)[meshVertexIndex] = importedUvs[sourceVertexIndex];
          } else if (uvsAreFaceVarying) {
            (*uvAttr)[meshVertexIndex] = importedUvs[indexOffset];
          } else {
            (*uvAttr)[meshVertexIndex] = QVector2D(0.0f, 0.0f);
          }
        }

        ++indexOffset;
      }

      if (shouldGenerateNormals) {
        const QVector3D polygonNormal = computePolygonNormal(polygonPositions);
        for (int vertexIndex : polygon) {
          (*normAttr)[vertexIndex] += polygonNormal;
        }
      }

      mesh->addPolygon(polygon);
    }

    if (shouldGenerateNormals) {
      for (int i = 0; i < normAttr->size(); ++i) {
        QVector3D normal = (*normAttr)[i];
        if (normal.lengthSquared() <= 1e-12f) {
          normal = QVector3D(0.0f, 0.0f, 1.0f);
        } else {
          normal.normalize();
        }
        (*normAttr)[i] = normal;
      }
    }

    mesh->updateBounds();
    return mesh;
  }
#ifdef ARTIFACT_WITH_OPENUSD
  SharedPtr<Mesh> loadWithUsdStage(const QString& path,
                                   MeshImporter::Backend backend) {
    lastBackend_ = backend;
    lastError_.clear();
    lastBaseColorTexture_.clear();
    lastMetallicRoughnessTexture_.clear();
    lastNormalTexture_.clear();
    lastEmissionTexture_.clear();
    lastOcclusionTexture_.clear();
    lastOpacityTexture_.clear();
    lastClearcoatRoughnessTexture_.clear();
    hasLastMetallicFactor_ = false;
    lastMetallicFactor_ = 0.0f;
    hasLastRoughnessFactor_ = false;
    lastRoughnessFactor_ = 0.0f;
    hasLastClearcoatFactor_ = false;
    lastClearcoatFactor_ = 0.0f;
    hasLastClearcoatRoughnessFactor_ = false;
    lastClearcoatRoughnessFactor_ = 0.03f;
    hasLastTransmissionFactor_ = false;
    lastTransmissionFactor_ = 0.0f;
    hasLastIorFactor_ = false;
    lastIorFactor_ = 1.5f;
    hasLastSheenFactor_ = false;
    lastSheenFactor_ = 0.0f;
    hasLastSheenRoughnessFactor_ = false;
    lastSheenRoughnessFactor_ = 0.5f;

    pxr::UsdStageRefPtr stage;
    if (cachedUsdStage_ && cachedUsdPath_ == path) {
      // Reuse the retained stage: reopening it on every animation tick would
      // drop the composition identity export relies on, and a stage opened
      // read-only is safe to re-traverse.
      stage = cachedUsdStage_;
    } else {
      stage = pxr::UsdStage::Open(path.toStdString());
      if (!stage) {
        lastError_ = QStringLiteral("usd: failed to open stage");
        cachedUsdStage_ = nullptr;
        cachedUsdPath_.clear();
        return nullptr;
      }
      // Retain the opened stage so `exportLoadedUsdStage` can write the source
      // composition back out verbatim (identity export).  The stage is owned by
      // the importer and cleared as soon as a different file is imported.
      cachedUsdStage_ = stage;
      cachedUsdPath_ = path;
    }

    pxr::UsdGeomXformCache xformCache;
    pxr::UsdShadeMaterialBindingAPI::BindingsCache bindingsCache;
    pxr::UsdShadeMaterialBindingAPI::CollectionQueryCache collectionQueryCache;

    // Collect every source mesh first so the total vertex/index counts are
    // known before the concatenated buffer is created.  The USD hierarchy is
    // not baked into the vertices: the per-mesh world transform travels
    // separately so the renderer can reproduce it with one instance per mesh.
    QVector<pxr::UsdGeomMesh> usdMeshes;
    for (const pxr::UsdPrim& prim : stage->Traverse()) {
      if (prim.IsA<pxr::UsdGeomMesh>()) {
        usdMeshes.push_back(pxr::UsdGeomMesh(prim));
      }
    }
    if (usdMeshes.isEmpty()) {
      lastError_ = QStringLiteral("usd: no Mesh prim found");
      cachedUsdStage_ = nullptr;
      cachedUsdPath_.clear();
      return nullptr;
    }

    int totalVertices = 0;
    for (const pxr::UsdGeomMesh& usdMesh : usdMeshes) {
      pxr::VtVec3fArray points;
      pxr::VtIntArray faceVertexIndices;
      pxr::VtIntArray faceVertexCounts;
      if (!usdMesh.GetPointsAttr().Get(&points) || points.empty() ||
          !usdMesh.GetFaceVertexIndicesAttr().Get(&faceVertexIndices) ||
          !usdMesh.GetFaceVertexCountsAttr().Get(&faceVertexCounts) ||
          faceVertexIndices.empty() || faceVertexCounts.empty()) {
        lastError_ = QStringLiteral(
            "usd: Mesh prim '%1' is missing points or face topology arrays")
                         .arg(QString::fromStdString(usdMesh.GetPath().GetString()));
        return nullptr;
      }
      std::string topologyReason;
      if (!pxr::UsdGeomMesh::ValidateTopology(faceVertexIndices, faceVertexCounts,
                                              points.size(), &topologyReason)) {
        lastError_ = QStringLiteral("usd: invalid mesh topology: %1")
                         .arg(QString::fromStdString(topologyReason));
        return nullptr;
      }
      // Normals or UVs authored face-varying force one mesh vertex per index.
      pxr::VtVec3fArray normals;
      const bool normalsFaceVarying =
          usdMesh.GetNormalsAttr().Get(&normals) &&
          normals.size() == faceVertexIndices.size() &&
          usdMesh.GetNormalsInterpolation() == pxr::UsdGeomTokens->faceVarying;
      bool uvsFaceVarying = false;
      if (const pxr::UsdGeomPrimvar uvPrimvar =
              pxr::UsdGeomPrimvarsAPI(usdMesh).GetPrimvar(
                  pxr::TfToken("st"))) {
        pxr::VtValue uvValue;
        if (uvPrimvar.Get(&uvValue) && uvValue.IsHolding<pxr::VtVec2fArray>()) {
          const pxr::VtVec2fArray& uvArray = uvValue.UncheckedGet<pxr::VtVec2fArray>();
          uvsFaceVarying =
              uvPrimvar.GetInterpolation() == pxr::UsdGeomTokens->faceVarying &&
              uvArray.size() == faceVertexIndices.size();
        }
      }
      const int meshVertexCount =
          (normalsFaceVarying || uvsFaceVarying)
              ? static_cast<int>(faceVertexIndices.size())
              : static_cast<int>(points.size());
      totalVertices += meshVertexCount;
    }

    auto mesh = makeShared<Mesh>();
    mesh->setVertexCount(totalVertices);
    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");

    sourceMeshes_.clear();
    sourceMeshes_.reserve(usdMeshes.size());
    int vertexBase = 0;
    int indexBase = 0;
    for (const pxr::UsdGeomMesh& usdMesh : usdMeshes) {
      pxr::VtVec3fArray points;
      pxr::VtIntArray faceVertexIndices;
      pxr::VtIntArray faceVertexCounts;
      usdMesh.GetPointsAttr().Get(&points);
      usdMesh.GetFaceVertexIndicesAttr().Get(&faceVertexIndices);
      usdMesh.GetFaceVertexCountsAttr().Get(&faceVertexCounts);

      pxr::VtVec3fArray normals;
      const bool hasNormals = usdMesh.GetNormalsAttr().Get(&normals);
      const bool normalsFaceVarying =
          hasNormals && normals.size() == faceVertexIndices.size() &&
          usdMesh.GetNormalsInterpolation() == pxr::UsdGeomTokens->faceVarying;
      pxr::VtVec2fArray uvs;
      bool uvsFaceVarying = false;
      if (const pxr::UsdGeomPrimvar uvPrimvar =
              pxr::UsdGeomPrimvarsAPI(usdMesh).GetPrimvar(
                  pxr::TfToken("st"))) {
        pxr::VtValue uvValue;
        if (uvPrimvar.Get(&uvValue) && uvValue.IsHolding<pxr::VtVec2fArray>()) {
          uvs = uvValue.Get<pxr::VtVec2fArray>();
          uvsFaceVarying =
              uvPrimvar.GetInterpolation() == pxr::UsdGeomTokens->faceVarying &&
              uvs.size() == faceVertexIndices.size();
        }
      }

      const bool needsFaceVaryingExpansion = normalsFaceVarying || uvsFaceVarying;
      const int localVertexCount =
          needsFaceVaryingExpansion
              ? static_cast<int>(faceVertexIndices.size())
              : static_cast<int>(points.size());
      const int slotFirstIndex = indexBase;

      int indexOffset = 0;
      for (int faceVertexCount : faceVertexCounts) {
        QVector<int> polygon;
        QVector<QVector3D> polygonPositions;
        polygon.reserve(faceVertexCount);
        polygonPositions.reserve(faceVertexCount);
        for (int i = 0; i < faceVertexCount; ++i) {
          const int sourceVertexIndex = faceVertexIndices[indexOffset];
          const int meshVertexIndex = vertexBase +
              (needsFaceVaryingExpansion ? indexOffset : sourceVertexIndex);
          polygon.push_back(meshVertexIndex);
          polygonPositions.push_back(QVector3D(
              points[sourceVertexIndex][0], points[sourceVertexIndex][1],
              points[sourceVertexIndex][2]));
          (*posAttr)[meshVertexIndex] = polygonPositions.back();
          if (hasNormals && !normalsFaceVarying &&
              normals.size() == points.size()) {
            (*normAttr)[meshVertexIndex] = QVector3D(
                normals[sourceVertexIndex][0], normals[sourceVertexIndex][1],
                normals[sourceVertexIndex][2]);
          } else if (normalsFaceVarying) {
            (*normAttr)[meshVertexIndex] =
                QVector3D(normals[indexOffset][0], normals[indexOffset][1],
                          normals[indexOffset][2]);
          } else {
            (*normAttr)[meshVertexIndex] = QVector3D(0.0f, 0.0f, 0.0f);
          }
          if (uvsFaceVarying) {
            (*uvAttr)[meshVertexIndex] =
                QVector2D(uvs[indexOffset][0], uvs[indexOffset][1]);
          } else if (!uvs.empty() && uvs.size() == points.size()) {
            (*uvAttr)[meshVertexIndex] =
                QVector2D(uvs[sourceVertexIndex][0], uvs[sourceVertexIndex][1]);
          } else {
            (*uvAttr)[meshVertexIndex] = QVector2D(0.0f, 0.0f);
          }
          ++indexOffset;
        }
        mesh->addPolygon(polygon);
      }

      SourceMeshEntry entry;
      entry.transform = usdMatrixToQMatrix(
          xformCache.GetLocalToWorldTransform(usdMesh.GetPrim()));
      readUsdPreviewSurfaceMaterial(usdMesh, &entry, &bindingsCache,
                                    &collectionQueryCache);
      sourceMeshes_.push_back(entry);
      mesh->addMaterialSlot(slotFirstIndex,
                           static_cast<int>(faceVertexIndices.size()),
                           static_cast<int>(sourceMeshes_.size()) - 1);

      // Normals are accumulated per polygon then normalized once the whole
      // mesh is built, so a per-mesh finalize would be incorrect; instead
      // smooth only the vertices this mesh owns.
      Q_UNUSED(localVertexCount);
      vertexBase += localVertexCount;
      indexBase += static_cast<int>(faceVertexIndices.size());
    }

    for (int i = 0; i < normAttr->size(); ++i) {
      QVector3D normal = (*normAttr)[i];
      if (normal.lengthSquared() <= 1e-12f) {
        normal = QVector3D(0.0f, 0.0f, 1.0f);
      } else {
        normal.normalize();
      }
      (*normAttr)[i] = normal;
    }

    if (!sourceMeshes_.isEmpty()) {
      const SourceMeshEntry& first = sourceMeshes_.front();
      lastBaseColorTexture_ = first.baseColorTexture;
      lastMetallicRoughnessTexture_ = first.metallicRoughnessTexture;
      lastNormalTexture_ = first.normalTexture;
      lastEmissionTexture_ = first.emissionTexture;
      lastOcclusionTexture_ = first.occlusionTexture;
      lastOpacityTexture_ = first.opacityTexture;
      lastClearcoatRoughnessTexture_ = first.clearcoatRoughnessTexture;
      lastMetallicFactor_ = first.metallic;
      hasLastMetallicFactor_ = first.hasMetallic;
      lastRoughnessFactor_ = first.roughness;
      hasLastRoughnessFactor_ = first.hasRoughness;
    }
    mesh->updateBounds();
    return mesh;
  }

  static QMatrix4x4 usdMatrixToQMatrix(const pxr::GfMatrix4d& matrix) {
    QMatrix4x4 result;
    for (int row = 0; row < 4; ++row) {
      for (int col = 0; col < 4; ++col) {
        result(row, col) = static_cast<float>(matrix[row][col]);
      }
    }
    return result;
  }


  void readUsdPreviewSurfaceMaterial(
      const pxr::UsdGeomMesh& usdMesh, SourceMeshEntry* entry,
      pxr::UsdShadeMaterialBindingAPI::BindingsCache* bindingsCache,
      pxr::UsdShadeMaterialBindingAPI::CollectionQueryCache* collectionQueryCache) {
    if (!entry) {
      return;
    }
    // ComputeBoundMaterial walks the namespace chain, so a mesh without its
    // own binding inherits the nearest ancestor's material the way USD
    // specifies, unlike GetDirectBinding which only looks at this prim.
    const pxr::UsdShadeMaterial material =
        pxr::UsdShadeMaterialBindingAPI(usdMesh.GetPrim())
            .ComputeBoundMaterial(bindingsCache, collectionQueryCache);
    if (!material) {
      return;
    }

    for (const pxr::UsdShadeOutput& output : material.GetSurfaceOutputs()) {
      pxr::UsdShadeConnectableAPI shaderSource;
      if (!pxr::UsdShadeConnectableAPI::GetConnectedSource(
              output.GetAttr(), &shaderSource, nullptr, nullptr)) {
        continue;
      }
      if (shaderSource.GetPrim().GetTypeName() !=
          pxr::TfToken("UsdPreviewSurface")) {
        continue;
      }
      const pxr::UsdShadeShader shader(shaderSource);

      readUsdShaderTextureInput(shader, "diffuseColor",
                                &entry->baseColorTexture);
      readUsdShaderTextureInput(shader, "metallicRoughness",
                                &entry->metallicRoughnessTexture);
      readUsdShaderTextureInput(shader, "normal",
                                &entry->normalTexture);
      readUsdShaderTextureInput(shader, "emissiveColor",
                                &entry->emissionTexture);
      readUsdShaderTextureInput(shader, "occlusion",
                                &entry->occlusionTexture);
      readUsdShaderTextureInput(shader, "opacity",
                                &entry->opacityTexture);
      readUsdShaderTextureInput(shader, "clearcoatRoughness",
                                &entry->clearcoatRoughnessTexture);

      if (const pxr::UsdShadeInput scalarInput =
              shader.GetInput(pxr::TfToken("metallic"))) {
        float value = 0.0f;
        if (scalarInput.Get(&value)) {
          entry->metallic = std::clamp(value, 0.0f, 1.0f);
          entry->hasMetallic = true;
        }
      }
      if (const pxr::UsdShadeInput scalarInput =
              shader.GetInput(pxr::TfToken("roughness"))) {
        float value = 0.0f;
        if (scalarInput.Get(&value)) {
          entry->roughness = std::clamp(value, 0.0f, 1.0f);
          entry->hasRoughness = true;
        }
      }
      return;
    }
  }

  void readUsdShaderTextureInput(const pxr::UsdShadeShader& shader,
                                 const char* inputName,
                                 QString* outPath) {
    if (!outPath) {
      return;
    }
    const pxr::UsdShadeInput input =
        shader.GetInput(pxr::TfToken(inputName));
    if (!input) {
      return;
    }
    pxr::SdfAssetPath assetPath;
    if (input.Get(&assetPath) && assetPath.GetAssetPath().size() > 0) {
      // Texture references are usually authored relative to the layer that
      // holds them, not to the process working directory.  Anchor on the
      // strongest authored spec so "textures/albedo.png" next to a referenced
      // material layer resolves correctly; SdfComputeAssetPathRelativeToLayer
      // returns the input untouched when it is already absolute.
      const pxr::SdfPropertySpecHandleVector specs =
          input.GetAttr().GetPropertyStack();
      const std::string authoredPath = assetPath.GetAssetPath();
      const std::string anchored =
          specs.empty() || !specs.front()
              ? authoredPath
              : pxr::SdfComputeAssetPathRelativeToLayer(specs.front()->GetLayer(),
                                                       authoredPath);
      *outPath = QDir::cleanPath(QString::fromStdString(anchored));
    }
  }
#endif

  SharedPtr<Mesh> loadPMD(const QString &path) {
    lastBackend_ = MeshImporter::Backend::PMD;
    lastError_.clear();
    lastBaseColorTexture_.clear();
    lastMetallicRoughnessTexture_.clear();
    lastNormalTexture_.clear();
    lastEmissionTexture_.clear();
    lastOcclusionTexture_.clear();
    lastOpacityTexture_.clear();
    lastClearcoatRoughnessTexture_.clear();

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      lastError_ = QStringLiteral("PMD: cannot open file");
      return nullptr;
    }

    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);

    char magic[3];
    stream.readRawData(magic, 3);
    if (memcmp(magic, "Pmd", 3) != 0) {
      lastError_ = QStringLiteral("PMD: invalid magic number");
      return nullptr;
    }

    float version;
    stream >> version;

    char name[20];
    char comment[256];
    stream.readRawData(name, 20);
    stream.readRawData(comment, 256);

    quint32 vertexCount;
    stream >> vertexCount;

    if (vertexCount == 0 || vertexCount > 1000000) {
      lastError_ = QStringLiteral("PMD: invalid vertex count");
      return nullptr;
    }

    auto mesh = makeShared<Mesh>();
    mesh->setVertexCount(static_cast<int>(vertexCount));

    auto posAttr = mesh->vertexAttributes().add<QVector3D>("position");
    auto boneIndicesAttr = mesh->vertexAttributes().add<QVector4D>("boneIndices");
    auto boneWeightsAttr = mesh->vertexAttributes().add<QVector4D>("boneWeights");
    auto normAttr = mesh->vertexAttributes().add<QVector3D>("normal");
    auto uvAttr = mesh->vertexAttributes().add<QVector2D>("uv");

    for (quint32 i = 0; i < vertexCount; i++) {
      float x, y, z;
      float nx, ny, nz;
      float u, v;

      stream >> x >> y >> z;
      stream >> nx >> ny >> nz;
      stream >> u >> v;

      (*posAttr)[i] = QVector3D(x, y, z);
      (*normAttr)[i] = QVector3D(nx, ny, nz);
      (*uvAttr)[i] = QVector2D(u, 1.0f - v);

      quint16 bone0 = 0;
      quint16 bone1 = 0;
      quint8 boneWeight = 0;
      quint8 edgeFlag = 0;
      stream >> bone0 >> bone1 >> boneWeight >> edgeFlag;
      if (stream.status() != QDataStream::Ok) {
        lastError_ = QStringLiteral("PMD: truncated vertex skin data");
        return nullptr;
      }
      (void)edgeFlag;

      const float firstWeight = std::clamp(
          static_cast<float>(boneWeight) / 100.0f, 0.0f, 1.0f);
      (*boneIndicesAttr)[i] = QVector4D(static_cast<float>(bone0),
                                         static_cast<float>(bone1), -1.0f, -1.0f);
      (*boneWeightsAttr)[i] = QVector4D(firstWeight, 1.0f - firstWeight,
                                         0.0f, 0.0f);
    }

    quint32 faceCount;
    stream >> faceCount;
    if (stream.status() != QDataStream::Ok || faceCount == 0 ||
        faceCount > 3000000 || (faceCount % 3) != 0) {
      lastError_ = QStringLiteral("PMD: invalid face index count");
      return nullptr;
    }

    for (quint32 i = 0; i < faceCount / 3; i++) {
      quint16 i0, i1, i2;
      stream >> i0 >> i1 >> i2;
      if (stream.status() != QDataStream::Ok || i0 >= vertexCount ||
          i1 >= vertexCount || i2 >= vertexCount) {
        lastError_ = QStringLiteral("PMD: face index out of range");
        return nullptr;
      }
      mesh->addPolygon(
          {static_cast<int>(i0), static_cast<int>(i1), static_cast<int>(i2)});
    }

    mesh->updateBounds();

    qInfo() << "PMD loaded: " << vertexCount << " vertices, " << faceCount / 3
            << " faces";
    return mesh;
  }
};

MeshImporter::MeshImporter() : impl_(new Impl()) {}
MeshImporter::~MeshImporter() { delete impl_; }

SharedPtr<Mesh> MeshImporter::importMeshFromFile(const UniString &path) {
  QString qpath = path.toQString();
  const QString ext = QFileInfo(qpath).suffix().toLower();
  impl_->importedPbrMaterials_.clear();
  impl_->lastBackend_ = MeshImporter::Backend::None;
  impl_->lastError_.clear();
  impl_->lastBaseColorTexture_.clear();
  if (ext != QStringLiteral("fbx") && impl_->cachedUfbxScene_) {
    ufbx_free_scene(impl_->cachedUfbxScene_);
    impl_->cachedUfbxScene_ = nullptr;
    impl_->cachedUfbxPath_.clear();
  }
#ifdef ARTIFACT_WITH_OPENUSD
  // Keep the retained stage only while the next import targets a USD file.
  // A plain mesh import must not leave a stale stage available for export.
  if (ext != QStringLiteral("usd") && ext != QStringLiteral("usda") &&
      ext != QStringLiteral("usdc") && ext != QStringLiteral("usdz")) {
    impl_->cachedUsdStage_ = nullptr;
    impl_->cachedUsdPath_.clear();
  }
#endif

  if (ext == QStringLiteral("fbx")) {
    return impl_->loadWithUfbx(qpath);
  }

  if (ext == QStringLiteral("obj")) {
    // TinyObjLoader owns Wavefront MTL interpretation, including the PBR
    // map extensions below. Prefer it for OBJ so a geometry-only ufbx parse
    // cannot hide the material textures; retain ufbx as a format fallback.
    if (auto mesh = impl_->loadWithTinyObj(qpath)) {
      return mesh;
    }
    qWarning() << "tinyobjloader fallback to ufbx for OBJ:" << qpath;
    return impl_->loadWithUfbx(qpath);
  }

  if (ext == QStringLiteral("gltf") || ext == QStringLiteral("glb")) {
    return impl_->loadWithGltf(qpath);
  }

  if (ext == QStringLiteral("pmd")) {
    return impl_->loadPMD(qpath);
  }

  if (ext == QStringLiteral("stl")) {
    return impl_->loadStl(qpath);
  }

  if (ext == QStringLiteral("ply")) {
    return impl_->loadPly(qpath);
  }

  if (ext == QStringLiteral("las")) {
    return impl_->loadLas(qpath);
  }

  if (ext == QStringLiteral("usda")) {
#ifdef ARTIFACT_WITH_OPENUSD
    // The regex parser below reads only the first Mesh prim and drops the
    // hierarchy and materials, so the stage loader is preferred whenever the
    // runtime is present.  It is still used as the fallback when the stage
    // cannot be opened, which keeps ASCII import working if OpenUSD's
    // file-format plugins failed to register.
    if (auto mesh = impl_->loadWithUsdStage(qpath, MeshImporter::Backend::Usda)) {
      return mesh;
    }
    qWarning() << "OpenUSD could not open" << qpath
               << "- falling back to the ASCII parser";
#endif
    return impl_->loadWithUsda(qpath);
  }

  if (ext == QStringLiteral("usd")) {
    QFile usdFile(qpath);
    const bool asciiUsd =
        usdFile.open(QIODevice::ReadOnly | QIODevice::Text) &&
        usdFile.read(64).contains("#usda");
#ifdef ARTIFACT_WITH_OPENUSD
    // ".usd" is a format alias that may hold ASCII or binary content; the
    // stage loader detects the actual format, so the sniff above only picks
    // the backend name.  ASCII content keeps the regex fallback for the same
    // reason as ".usda".
    if (auto mesh = impl_->loadWithUsdStage(
            qpath, asciiUsd ? MeshImporter::Backend::Usda
                            : MeshImporter::Backend::Usdc)) {
      return mesh;
    }
    if (!asciiUsd) {
      return nullptr;
    }
    qWarning() << "OpenUSD could not open" << qpath
               << "- falling back to the ASCII parser";
    return impl_->loadWithUsda(qpath);
#else
    if (asciiUsd) {
      return impl_->loadWithUsda(qpath);
    }
    qWarning() << "USD import requested but no binary/OpenUSD runtime is wired into MeshImporter:" << qpath;
    impl_->lastError_ = QStringLiteral(
        "USD import for .usd requires either ASCII USDA content or an OpenUSD runtime. "
        "This build only supports the ASCII USDA subset.");
    return nullptr;
#endif
  }

  if (ext == QStringLiteral("usdc") || ext == QStringLiteral("usdz")) {
#ifdef ARTIFACT_WITH_OPENUSD
    return impl_->loadWithUsdStage(
        qpath, ext == QStringLiteral("usdc") ? MeshImporter::Backend::Usdc
                                             : MeshImporter::Backend::Usdz);
#else
    qWarning() << "USD import requested but no USD runtime is wired into MeshImporter:" << qpath;
    impl_->lastError_ = QStringLiteral(
        "USD import is not wired into this build yet (%1). "
        "This build currently supports ASCII USDA only; USDC/USDZ still require OpenUSD integration.")
                            .arg(QStringView{ext});
    return nullptr;
#endif
  }

  qWarning() << "Unsupported mesh format:" << ext;
  impl_->lastError_ =
      QStringLiteral("unsupported format: %1").arg(QStringView{ext});
  return nullptr;
}

SharedPtr<Mesh> MeshImporter::importMeshFromFileAtTime(
    const UniString& path, const double time, const int clipIndex) {
  const QString qpath = path.toQString();
  const QString ext = QFileInfo(qpath).suffix().toLower();
  if (ext == QStringLiteral("gltf") || ext == QStringLiteral("glb")) {
    if (impl_->cachedUfbxScene_) {
      ufbx_free_scene(impl_->cachedUfbxScene_);
      impl_->cachedUfbxScene_ = nullptr;
      impl_->cachedUfbxPath_.clear();
    }
#ifdef ARTIFACT_WITH_OPENUSD
    impl_->cachedUsdStage_ = nullptr;
    impl_->cachedUsdPath_.clear();
#endif
    return impl_->loadWithGltf(qpath);
  }
  if (ext == QStringLiteral("fbx")) {
    return impl_->loadWithUfbx(qpath, time, clipIndex);
  }
#ifdef ARTIFACT_WITH_OPENUSD
  // A USD stage has no time-varying re-import in this build, so re-reading the
  // same file on every animation tick would reopen the stage and drop the
  // retained composition that identity export depends on.  Reuse the retained
  // stage and only re-derive the flattened mesh from it.
  if (impl_->cachedUsdStage_ && impl_->cachedUsdPath_ == qpath &&
      (ext == QStringLiteral("usd") || ext == QStringLiteral("usda") ||
       ext == QStringLiteral("usdc") || ext == QStringLiteral("usdz"))) {
    return impl_->loadWithUsdStage(qpath, impl_->lastBackend_);
  }
#endif
  return importMeshFromFile(path);
}

bool MeshImporter::updateSkinPose(const UniString& path, const double time,
                                  const int clipIndex, Mesh& mesh) {
  return impl_ &&
         impl_->updateSkinPose(path.toQString(), time, clipIndex, mesh);
}

MeshImporter::Backend MeshImporter::lastBackend() const {
  return impl_ ? impl_->lastBackend_ : MeshImporter::Backend::None;
}

QString MeshImporter::lastError() const {
  return impl_ ? impl_->lastError_ : QString();
}

QString MeshImporter::lastBaseColorTexture() const {
  return impl_ ? impl_->lastBaseColorTexture_ : QString();
}

QString MeshImporter::lastMetallicRoughnessTexture() const {
  return impl_ ? impl_->lastMetallicRoughnessTexture_ : QString();
}

QString MeshImporter::lastNormalTexture() const {
  return impl_ ? impl_->lastNormalTexture_ : QString();
}

QString MeshImporter::lastEmissionTexture() const {
  return impl_ ? impl_->lastEmissionTexture_ : QString();
}

QString MeshImporter::lastOcclusionTexture() const {
  return impl_ ? impl_->lastOcclusionTexture_ : QString();
}

QString MeshImporter::lastOpacityTexture() const {
  return impl_ ? impl_->lastOpacityTexture_ : QString();
}

QString MeshImporter::lastClearcoatRoughnessTexture() const {
  return impl_ ? impl_->lastClearcoatRoughnessTexture_ : QString();
}

bool MeshImporter::hasLastMetallicFactor() const {
  return impl_ ? impl_->hasLastMetallicFactor_ : false;
}

float MeshImporter::lastMetallicFactor() const {
  return impl_ ? impl_->lastMetallicFactor_ : 0.0f;
}

bool MeshImporter::hasLastRoughnessFactor() const {
  return impl_ ? impl_->hasLastRoughnessFactor_ : false;
}

float MeshImporter::lastRoughnessFactor() const {
  return impl_ ? impl_->lastRoughnessFactor_ : 0.5f;
}

bool MeshImporter::hasLastClearcoatFactor() const {
  return impl_ && impl_->hasLastClearcoatFactor_;
}

float MeshImporter::lastClearcoatFactor() const {
  return impl_ ? impl_->lastClearcoatFactor_ : 0.0f;
}

bool MeshImporter::hasLastClearcoatRoughnessFactor() const {
  return impl_ && impl_->hasLastClearcoatRoughnessFactor_;
}

float MeshImporter::lastClearcoatRoughnessFactor() const {
  return impl_ ? impl_->lastClearcoatRoughnessFactor_ : 0.03f;
}

bool MeshImporter::hasLastTransmissionFactor() const {
  return impl_ && impl_->hasLastTransmissionFactor_;
}

float MeshImporter::lastTransmissionFactor() const {
  return impl_ ? impl_->lastTransmissionFactor_ : 0.0f;
}

bool MeshImporter::hasLastIorFactor() const {
  return impl_ && impl_->hasLastIorFactor_;
}

float MeshImporter::lastIorFactor() const {
  return impl_ ? impl_->lastIorFactor_ : 1.5f;
}

bool MeshImporter::hasLastSheenFactor() const {
  return impl_ && impl_->hasLastSheenFactor_;
}

float MeshImporter::lastSheenFactor() const {
  return impl_ ? impl_->lastSheenFactor_ : 0.0f;
}

bool MeshImporter::hasLastSheenRoughnessFactor() const {
  return impl_ && impl_->hasLastSheenRoughnessFactor_;
}

float MeshImporter::lastSheenRoughnessFactor() const {
  return impl_ ? impl_->lastSheenRoughnessFactor_ : 0.5f;
}

const std::vector<MeshImporter::ImportedPbrMaterial>&
MeshImporter::importedPbrMaterials() const {
  static const std::vector<ImportedPbrMaterial> empty;
  return impl_ ? impl_->importedPbrMaterials_ : empty;
}

const std::vector<MeshImporter::ImportedCamera>&
MeshImporter::importedCameras() const {
  static const std::vector<ImportedCamera> empty;
  return impl_ ? impl_->importedCameras_ : empty;
}

const std::vector<MeshImporter::ImportedLight>&
MeshImporter::importedLights() const {
  static const std::vector<ImportedLight> empty;
  return impl_ ? impl_->importedLights_ : empty;
}

int MeshImporter::sourceMeshCount() const {
  return impl_ ? impl_->sourceMeshes_.size() : 0;
}

namespace {

// Guards the static empty vectors handed back by the per-source-mesh
// accessors so a stage without multiple meshes never allocates.
const std::vector<MeshImporter::SourceMeshTransform>& emptyTransforms() {
  static const std::vector<MeshImporter::SourceMeshTransform> kEmpty;
  return kEmpty;
}
const std::vector<UniString>& emptyTexturePaths() {
  static const std::vector<UniString> kEmpty;
  return kEmpty;
}
const std::vector<float>& emptyFactors() {
  static const std::vector<float> kEmpty;
  return kEmpty;
}

} // namespace

const std::vector<MeshImporter::SourceMeshTransform>&
MeshImporter::sourceMeshTransforms() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTransforms();
  }
  std::vector<SourceMeshTransform>& scratch = impl_->transformScratch_;
  scratch.clear();
  scratch.reserve(static_cast<std::size_t>(impl_->sourceMeshes_.size()));
  for (const auto& entry : impl_->sourceMeshes_) {
    SourceMeshTransform transform;
    const float* data = entry.transform.constData();
    for (int row = 0; row < 4; ++row) {
      for (int col = 0; col < 4; ++col) {
        transform.transform[row * 4 + col] = data[col * 4 + row];
      }
    }
    scratch.push_back(transform);
  }
  return scratch;
}

namespace {

// Collects one field across the importer's per-source-mesh entries.  The
// importer keeps its own scratch buffer so the returned reference stays valid
// until the next accessor call instead of relying on a shared temporary.
template <typename Entry, typename Source, typename Destination>
const std::vector<Destination>& collectSourceMeshField(
    const QVector<Entry>& entries, Source Entry::*field, std::vector<Destination>& scratch) {
  scratch.clear();
  scratch.reserve(static_cast<std::size_t>(entries.size()));
  for (const auto& entry : entries) {
    scratch.emplace_back(entry.*field);
  }
  return scratch;
}

} // namespace

const std::vector<UniString>& MeshImporter::sourceMeshBaseColorTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::baseColorTexture,
                                impl_->baseColorTextureScratch_);
}

const std::vector<UniString>&
MeshImporter::sourceMeshMetallicRoughnessTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(
      impl_->sourceMeshes_,
      &Impl::SourceMeshEntry::metallicRoughnessTexture,
      impl_->metallicRoughnessTextureScratch_);
}

const std::vector<UniString>& MeshImporter::sourceMeshNormalTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::normalTexture,
                                impl_->normalTextureScratch_);
}

const std::vector<UniString>& MeshImporter::sourceMeshEmissionTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::emissionTexture,
                                impl_->emissionTextureScratch_);
}

const std::vector<UniString>& MeshImporter::sourceMeshOcclusionTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::occlusionTexture,
                                impl_->occlusionTextureScratch_);
}

const std::vector<UniString>& MeshImporter::sourceMeshOpacityTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::opacityTexture,
                                impl_->opacityTextureScratch_);
}

const std::vector<UniString>&
MeshImporter::sourceMeshClearcoatRoughnessTextures() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyTexturePaths();
  }
  return collectSourceMeshField(
      impl_->sourceMeshes_,
      &Impl::SourceMeshEntry::clearcoatRoughnessTexture,
      impl_->clearcoatRoughnessTextureScratch_);
}

const std::vector<float>& MeshImporter::sourceMeshMetallicFactors() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyFactors();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::metallic,
                                impl_->metallicFactorScratch_);
}

const std::vector<float>& MeshImporter::sourceMeshRoughnessFactors() const {
  if (!impl_ || impl_->sourceMeshes_.isEmpty()) {
    return emptyFactors();
  }
  return collectSourceMeshField(impl_->sourceMeshes_,
                                &Impl::SourceMeshEntry::roughness,
                                impl_->roughnessFactorScratch_);
}

bool MeshImporter::hasSourceMeshMetallicFactor(int index) const {
  return impl_ && index >= 0 && index < impl_->sourceMeshes_.size() &&
         impl_->sourceMeshes_[index].hasMetallic;
}

bool MeshImporter::hasSourceMeshRoughnessFactor(int index) const {
  return impl_ && index >= 0 && index < impl_->sourceMeshes_.size() &&
         impl_->sourceMeshes_[index].hasRoughness;
}

bool MeshImporter::hasLoadedUsdStage() const {
#ifdef ARTIFACT_WITH_OPENUSD
  return impl_ && impl_->cachedUsdStage_ && !impl_->cachedUsdPath_.isEmpty();
#else
  return false;
#endif
}

QString MeshImporter::loadedUsdPath() const {
#ifdef ARTIFACT_WITH_OPENUSD
  return impl_ ? impl_->cachedUsdPath_ : QString();
#else
  return QString();
#endif
}

bool MeshImporter::exportLoadedUsdStage(const UniString& outputPath) {
  if (!impl_) {
    return false;
  }
#ifdef ARTIFACT_WITH_OPENUSD
  if (!impl_->cachedUsdStage_) {
    impl_->lastError_ = QStringLiteral(
        "usd export: no USD stage is currently loaded");
    return false;
  }
  const QString target = outputPath.toQString();
  if (target.isEmpty()) {
    impl_->lastError_ = QStringLiteral("usd export: output path is empty");
    return false;
  }
  const QString parentDirectory = QFileInfo(target).absolutePath();
  if (!parentDirectory.isEmpty() && !QDir().mkpath(parentDirectory)) {
    impl_->lastError_ = QStringLiteral(
        "usd export: cannot create output directory %1").arg(parentDirectory);
    return false;
  }

  // The destination extension selects the file format.  SdfLayer::Export
  // writes a copy without renaming the retained stage's own file, so the layer
  // can still be saved back to its source afterwards.  A ".usdz" destination
  // must not go through Export: SdfUsdzFileFormat::WriteToFile is a hard error
  // ("Writing usdz layers is not allowed via this API"), and a package has to
  // be assembled from the layer's dependencies instead.
  const bool wantsUsdz =
      QFileInfo(target).suffix().compare(QStringLiteral("usdz"),
                                         Qt::CaseInsensitive) == 0;
  const bool exported =
      wantsUsdz
          ? pxr::UsdUtilsCreateNewUsdzPackage(
                pxr::SdfAssetPath(
                    impl_->cachedUsdStage_->GetRootLayer()->GetRealPath()),
                target.toStdString())
          : impl_->cachedUsdStage_->GetRootLayer()->Export(target.toStdString());
  if (!exported) {
    impl_->lastError_ =
        QStringLiteral("usd export: failed to export stage to %1")
            .arg(target);
    return false;
  }
  impl_->lastError_.clear();
  return true;
#else
  impl_->lastError_ = QStringLiteral(
      "usd export: this build has no OpenUSD runtime");
  return false;
#endif
}

}; // namespace ArtifactCore
