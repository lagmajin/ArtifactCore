module;
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

module Graphics.GaussianSplat;

import Utils.String.UniString;

namespace ArtifactCore {

namespace {

enum class PlyType {
    Int8,
    UInt8,
    Int16,
    UInt16,
    Int32,
    UInt32,
    Float32,
    Float64,
};

std::size_t plyTypeSize(PlyType type)
{
    switch (type) {
    case PlyType::Int8:
    case PlyType::UInt8:
        return 1;
    case PlyType::Int16:
    case PlyType::UInt16:
        return 2;
    case PlyType::Int32:
    case PlyType::UInt32:
    case PlyType::Float32:
        return 4;
    case PlyType::Float64:
        return 8;
    }
    return 0;
}

bool plyTypeFromName(std::string_view name, PlyType& outType)
{
    if (name == "char" || name == "int8") {
        outType = PlyType::Int8;
    } else if (name == "uchar" || name == "uint8") {
        outType = PlyType::UInt8;
    } else if (name == "short" || name == "int16") {
        outType = PlyType::Int16;
    } else if (name == "ushort" || name == "uint16") {
        outType = PlyType::UInt16;
    } else if (name == "int" || name == "int32") {
        outType = PlyType::Int32;
    } else if (name == "uint" || name == "uint32") {
        outType = PlyType::UInt32;
    } else if (name == "float" || name == "float32") {
        outType = PlyType::Float32;
    } else if (name == "double" || name == "float64") {
        outType = PlyType::Float64;
    } else {
        return false;
    }
    return true;
}

double readPlyValueLE(const char* data, PlyType type)
{
    switch (type) {
    case PlyType::Int8: {
        std::int8_t v = 0;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::UInt8: {
        std::uint8_t v = 0;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::Int16: {
        std::int16_t v = 0;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::UInt16: {
        std::uint16_t v = 0;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::Int32: {
        std::int32_t v = 0;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::UInt32: {
        std::uint32_t v = 0;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::Float32: {
        float v = 0.0f;
        std::memcpy(&v, data, sizeof(v));
        return static_cast<double>(v);
    }
    case PlyType::Float64: {
        double v = 0.0;
        std::memcpy(&v, data, sizeof(v));
        return v;
    }
    }
    return 0.0;
}

std::vector<std::string_view> splitTokens(std::string_view line)
{
    std::vector<std::string_view> tokens;
    std::size_t pos = 0;
    while (pos < line.size()) {
        while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t' || line[pos] == '\r')) {
            ++pos;
        }
        if (pos >= line.size()) {
            break;
        }
        std::size_t end = pos;
        while (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != '\r') {
            ++end;
        }
        tokens.push_back(line.substr(pos, end - pos));
        pos = end;
    }
    return tokens;
}

bool fail(UniString& outError, const std::string& message)
{
    outError = UniString(message);
    return false;
}

float sigmoid(float x)
{
    const float clamped = std::clamp(x, -30.0f, 30.0f);
    return 1.0f / (1.0f + std::exp(-clamped));
}

} // namespace

bool loadGaussianSplatPly(const UniString& path,
                          GaussianSplatCloud& outCloud,
                          UniString& outError)
{
    outCloud.splats.clear();
    outError = UniString("");

    const std::string pathString(path);
    std::ifstream file(pathString, std::ios::binary);
    if (!file) {
        return fail(outError, "GaussianSplat: cannot open file: " + pathString);
    }
    const std::string content{std::istreambuf_iterator<char>(file),
                              std::istreambuf_iterator<char>()};
    if (content.empty()) {
        return fail(outError, "GaussianSplat: empty file: " + pathString);
    }

    // Header ends at the end_header line; binary/ascii data follows.
    std::size_t headerEnd = std::string::npos;
    {
        std::size_t pos = 0;
        while (pos < content.size()) {
            const std::size_t nl = content.find('\n', pos);
            const std::size_t lineEnd = nl == std::string::npos ? content.size() : nl;
            std::string_view line(content.data() + pos, lineEnd - pos);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            if (line == "end_header") {
                headerEnd = nl == std::string::npos ? content.size() : nl + 1;
                break;
            }
            pos = lineEnd + 1;
        }
    }
    if (headerEnd == std::string::npos) {
        return fail(outError, "GaussianSplat: PLY header has no end_header");
    }

    enum class Format { Ascii, BinaryLittleEndian, Unsupported };
    Format format = Format::Unsupported;
    std::int64_t vertexCount = -1;
    bool inVertexElement = false;
    std::vector<PlyType> vertexTypes;
    std::vector<std::string> vertexNames;
    {
        std::size_t pos = 0;
        while (pos < headerEnd) {
            const std::size_t nl = content.find('\n', pos);
            const std::size_t lineEnd = nl == std::string::npos ? headerEnd : nl;
            std::string_view line(content.data() + pos, lineEnd - pos);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            const std::vector<std::string_view> tokens = splitTokens(line);
            if (tokens.size() >= 2 && tokens[0] == "format") {
                if (tokens[1] == "ascii") {
                    format = Format::Ascii;
                } else if (tokens[1] == "binary_little_endian") {
                    format = Format::BinaryLittleEndian;
                }
            } else if (tokens.size() >= 3 && tokens[0] == "element") {
                inVertexElement = tokens[1] == "vertex";
                if (inVertexElement) {
                    vertexCount = std::stoll(std::string(tokens[2]));
                }
            } else if (tokens.size() >= 3 && tokens[0] == "property" && inVertexElement) {
                PlyType type{};
                if (!plyTypeFromName(tokens[1], type)) {
                    return fail(outError,
                                "GaussianSplat: unsupported PLY property type: " +
                                    std::string(tokens[1]));
                }
                vertexTypes.push_back(type);
                vertexNames.emplace_back(tokens[2]);
            }
            if (nl == std::string::npos) {
                break;
            }
            pos = nl + 1;
        }
    }
    if (format == Format::Unsupported) {
        return fail(outError, "GaussianSplat: unsupported PLY format (expected ascii or binary_little_endian)");
    }
    if (vertexCount < 0) {
        return fail(outError, "GaussianSplat: PLY has no vertex element");
    }

    std::unordered_map<std::string, std::size_t> indexByName;
    for (std::size_t i = 0; i < vertexNames.size(); ++i) {
        indexByName.emplace(vertexNames[i], i);
    }
    const char* required[] = {"x", "y", "z",
                              "f_dc_0", "f_dc_1", "f_dc_2",
                              "opacity",
                              "scale_0", "scale_1", "scale_2",
                              "rot_0", "rot_1", "rot_2", "rot_3"};
    for (const char* name : required) {
        if (indexByName.find(name) == indexByName.end()) {
            return fail(outError,
                        std::string("GaussianSplat: missing required PLY property: ") + name);
        }
    }
    const auto prop = [&](const char* name) { return indexByName.at(name); };
    const std::size_t ix = prop("x"), iy = prop("y"), iz = prop("z");
    const std::size_t idc0 = prop("f_dc_0"), idc1 = prop("f_dc_1"), idc2 = prop("f_dc_2");
    const std::size_t iopacity = prop("opacity");
    const std::size_t iscale0 = prop("scale_0"), iscale1 = prop("scale_1"), iscale2 = prop("scale_2");
    const std::size_t irot0 = prop("rot_0"), irot1 = prop("rot_1"), irot2 = prop("rot_2"), irot3 = prop("rot_3");

    constexpr float kShC0 = 0.28209479177387814f;
    outCloud.splats.reserve(static_cast<std::size_t>(vertexCount));

    const auto appendSplat = [&](const std::vector<double>& values) {
        const float px = static_cast<float>(values[ix]);
        const float py = static_cast<float>(values[iy]);
        const float pz = static_cast<float>(values[iz]);
        if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz)) {
            return; // skip non-finite splats instead of failing the cloud
        }
        GaussianSplat splat;
        splat.position[0] = px;
        splat.position[1] = py;
        splat.position[2] = pz;
        splat.color[0] = std::max(0.0f, 0.5f + kShC0 * static_cast<float>(values[idc0]));
        splat.color[1] = std::max(0.0f, 0.5f + kShC0 * static_cast<float>(values[idc1]));
        splat.color[2] = std::max(0.0f, 0.5f + kShC0 * static_cast<float>(values[idc2]));
        splat.opacity = sigmoid(static_cast<float>(values[iopacity]));
        splat.scale[0] = std::exp(std::clamp(static_cast<float>(values[iscale0]), -20.0f, 10.0f));
        splat.scale[1] = std::exp(std::clamp(static_cast<float>(values[iscale1]), -20.0f, 10.0f));
        splat.scale[2] = std::exp(std::clamp(static_cast<float>(values[iscale2]), -20.0f, 10.0f));
        // PLY stores rotation as (w, x, y, z); store normalized xyzw.
        const float qw = static_cast<float>(values[irot0]);
        const float qx = static_cast<float>(values[irot1]);
        const float qy = static_cast<float>(values[irot2]);
        const float qz = static_cast<float>(values[irot3]);
        const float lenSq = qx * qx + qy * qy + qz * qz + qw * qw;
        if (std::isfinite(lenSq) && lenSq > 1e-12f) {
            const float invLen = 1.0f / std::sqrt(lenSq);
            splat.rotation[0] = qx * invLen;
            splat.rotation[1] = qy * invLen;
            splat.rotation[2] = qz * invLen;
            splat.rotation[3] = qw * invLen;
        } else {
            splat.rotation[0] = 0.0f;
            splat.rotation[1] = 0.0f;
            splat.rotation[2] = 0.0f;
            splat.rotation[3] = 1.0f;
        }
        outCloud.splats.push_back(splat);
    };

    if (format == Format::BinaryLittleEndian) {
        std::size_t stride = 0;
        for (const PlyType type : vertexTypes) {
            stride += plyTypeSize(type);
        }
        const std::size_t needed =
            headerEnd + static_cast<std::size_t>(vertexCount) * stride;
        if (content.size() < needed) {
            outCloud.splats.clear();
            return fail(outError, "GaussianSplat: binary PLY data is truncated");
        }
        std::vector<double> values(vertexTypes.size(), 0.0);
        for (std::int64_t v = 0; v < vertexCount; ++v) {
            const char* row = content.data() + headerEnd +
                              static_cast<std::size_t>(v) * stride;
            std::size_t offset = 0;
            for (std::size_t p = 0; p < vertexTypes.size(); ++p) {
                values[p] = readPlyValueLE(row + offset, vertexTypes[p]);
                offset += plyTypeSize(vertexTypes[p]);
            }
            appendSplat(values);
        }
    } else {
        std::istringstream stream(content.substr(headerEnd));
        std::vector<double> values(vertexTypes.size(), 0.0);
        for (std::int64_t v = 0; v < vertexCount; ++v) {
            bool ok = true;
            for (double& value : values) {
                if (!(stream >> value)) {
                    ok = false;
                    break;
                }
            }
            if (!ok) {
                outCloud.splats.clear();
                return fail(outError, "GaussianSplat: ascii PLY data is truncated");
            }
            appendSplat(values);
        }
    }

    return true;
}

} // namespace ArtifactCore
