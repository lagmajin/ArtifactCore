module;
#include <utility>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <limits>
#include <vector>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QJsonValue>
#include <QString>
#include <QtGlobal>

module Artifact.ShaderNode.Core;

import Core.ArtifactString;
import Container.Debug;
import Container.NamedVector;
import Core.ArtifactHashMap;

namespace Artifact {
namespace ShaderNode {

    namespace {
    constexpr MaterialGraphValueOperationDescriptor
        kMaterialGraphValueOperations[] = {
            {"Value", "artifact.value.constant.scalar", 1u},
            {"RGB", "artifact.value.constant.color", 1u},
            {"TexCoord", "artifact.value.geometry.texture_coordinates", 1u},
            {"ImageTexture", "artifact.value.texture.image_2d", 1u},
            {"Noise", "artifact.value.texture.noise", 1u},
            {"Voronoi", "artifact.value.texture.voronoi", 1u},
            {"Checker", "artifact.value.texture.checker", 1u},
            {"Gradient", "artifact.value.texture.gradient", 1u},
            {"Math", "artifact.value.math.scalar", 1u},
            {"MixRGB", "artifact.value.color.mix", 1u},
            {"ColorRamp", "artifact.value.color.ramp", 1u},
            {"Geometry", "artifact.value.geometry.attributes", 1u},
            {"Fresnel", "artifact.value.lighting.fresnel", 1u},
            {"LayerWeight", "artifact.value.lighting.layer_weight", 1u},
            {"Blackbody", "artifact.value.color.blackbody", 1u},
            {"NormalMap", "artifact.value.normal.map", 1u},
            {"Bump", "artifact.value.normal.bump", 1u},
            {"Invert", "artifact.value.color.invert", 1u},
            {"Gamma", "artifact.value.color.gamma", 1u},
            {"HueSatVal", "artifact.value.color.hue_sat_value", 1u},
            {"Luminance", "artifact.value.color.luminance", 1u},
            {"SeparateColor", "artifact.value.color.separate", 1u},
            {"CombineColor", "artifact.value.color.combine", 1u},
            {"SeparateXYZ", "artifact.value.vector3.separate_xyz", 1u},
            {"CombineXYZ", "artifact.value.vector3.combine_xyz", 1u},
            {"VectorMath", "artifact.value.vector3.math", 1u},
            {"Vector3Scale", "artifact.value.vector3.scale", 1u},
            {"Vector3Dot", "artifact.value.vector3.dot", 1u},
            {"Vector3Cross", "artifact.value.vector3.cross", 1u},
            {"Vector3Distance", "artifact.value.vector3.distance", 1u},
            {"Vector3Length", "artifact.value.vector3.length", 1u},
            {"Vector3Normalize", "artifact.value.vector3.normalize", 1u},
            {"Mapping3D", "artifact.value.vector3.mapping", 1u},
            {"Mapping", "artifact.value.vector2.mapping", 1u},
            {"MapRange", "artifact.value.math.map_range", 1u},
            {"Clamp", "artifact.value.math.clamp", 1u},
            {"LegacyColor", "artifact.value.legacy.color", 1u},
            {"LegacyAdd", "artifact.value.legacy.scalar_add", 1u},
        };

    constexpr MaterialGraphSurfaceOperationDescriptor
        kMaterialGraphSurfaceOperations[] = {
            {MaterialGraphSurfaceNodeKind::DefaultPrincipled,
             "DefaultPrincipled", "artifact.surface.default_principled", 1u},
            {MaterialGraphSurfaceNodeKind::Principled,
             "Principled", "artifact.surface.principled_bsdf", 1u},
            {MaterialGraphSurfaceNodeKind::Diffuse,
             "DiffuseBSDF", "artifact.surface.diffuse_bsdf", 1u},
            {MaterialGraphSurfaceNodeKind::Glossy,
             "GlossyBSDF", "artifact.surface.glossy_bsdf", 1u},
            {MaterialGraphSurfaceNodeKind::Glass,
             "GlassBSDF", "artifact.surface.glass_bsdf", 1u},
            {MaterialGraphSurfaceNodeKind::Holdout,
             "Holdout", "artifact.surface.holdout", 1u},
            {MaterialGraphSurfaceNodeKind::Emission,
             "Emission", "artifact.surface.emission", 1u},
            {MaterialGraphSurfaceNodeKind::Mix,
             "MixShader", "artifact.surface.mix", 1u},
        };
    }

    const MaterialGraphValueOperationDescriptor*
    findMaterialGraphValueOperationDescriptor(
        const std::string& operationId, unsigned int schemaVersion) {
        for (const auto& descriptor : kMaterialGraphValueOperations) {
            if (descriptor.operationId &&
                operationId == descriptor.operationId &&
                schemaVersion == descriptor.schemaVersion) {
                return &descriptor;
            }
        }
        return nullptr;
    }

    const MaterialGraphValueOperationDescriptor*
    findCurrentMaterialGraphValueOperationDescriptor(
        const std::string& operationId) {
        const MaterialGraphValueOperationDescriptor* current = nullptr;
        for (const auto& descriptor : kMaterialGraphValueOperations) {
            if (descriptor.operationId &&
                operationId == descriptor.operationId &&
                (!current || descriptor.schemaVersion > current->schemaVersion)) {
                current = &descriptor;
            }
        }
        return current;
    }

    const MaterialGraphSurfaceOperationDescriptor*
    findMaterialGraphSurfaceOperationDescriptor(
        MaterialGraphSurfaceNodeKind kind, unsigned int schemaVersion) {
        for (const auto& descriptor : kMaterialGraphSurfaceOperations) {
            if (descriptor.kind == kind &&
                descriptor.schemaVersion == schemaVersion) {
                return &descriptor;
            }
        }
        return nullptr;
    }

    const MaterialGraphSurfaceOperationDescriptor*
    findCurrentMaterialGraphSurfaceOperationDescriptor(
        MaterialGraphSurfaceNodeKind kind) {
        const MaterialGraphSurfaceOperationDescriptor* current = nullptr;
        for (const auto& descriptor : kMaterialGraphSurfaceOperations) {
            if (descriptor.kind == kind &&
                (!current || descriptor.schemaVersion > current->schemaVersion)) {
                current = &descriptor;
            }
        }
        return current;
    }

    namespace {
    std::string matFloatLit(float v);

    // Minimal std::format replacement for this file. Supported placeholder
    // forms: {} (sequential), {N} (indexed), and {:spec} with the spec
    // subset [0][width][.precision][type]. The parsing/rendering core is
    // non-template; only the per-argument type dispatch in makeShaderFmtArg
    // is templated, and each instantiation is a few stores. This keeps
    // <format> (one of the slowest standard headers to parse) out of the
    // build.
    struct ShaderFmtArg {
        enum class Kind { Signed, Unsigned, Double, Float, Bool, Char, String, Pointer };
        Kind kind = Kind::String;
        long long signedValue = 0;
        unsigned long long unsignedValue = 0;
        double doubleValue = 0.0;
        float floatValue = 0.0f;
        bool boolValue = false;
        char charValue = 0;
        const char* textData = "";
        std::size_t textSize = 0;
    };

    template<typename T>
    ShaderFmtArg makeShaderFmtArg(T&& value) {
        using Decayed = std::decay_t<T>;
        ShaderFmtArg arg;
        if constexpr (std::is_same_v<Decayed, bool>) {
            arg.kind = ShaderFmtArg::Kind::Bool;
            arg.boolValue = value;
        } else if constexpr (std::is_same_v<Decayed, char>) {
            arg.kind = ShaderFmtArg::Kind::Char;
            arg.charValue = value;
        } else if constexpr (std::is_same_v<Decayed, float>) {
            arg.kind = ShaderFmtArg::Kind::Float;
            arg.floatValue = value;
        } else if constexpr (std::is_floating_point_v<Decayed>) {
            arg.kind = ShaderFmtArg::Kind::Double;
            arg.doubleValue = static_cast<double>(value);
        } else if constexpr (std::is_integral_v<Decayed>) {
            if constexpr (std::is_signed_v<Decayed>) {
                arg.kind = ShaderFmtArg::Kind::Signed;
                arg.signedValue = static_cast<long long>(value);
                arg.unsignedValue = static_cast<unsigned long long>(value);
            } else {
                arg.kind = ShaderFmtArg::Kind::Unsigned;
                arg.unsignedValue = static_cast<unsigned long long>(value);
                arg.signedValue = static_cast<long long>(value);
            }
        } else if constexpr (std::is_enum_v<Decayed>) {
            arg.kind = ShaderFmtArg::Kind::Signed;
            arg.signedValue = static_cast<long long>(
                static_cast<std::underlying_type_t<Decayed>>(value));
            arg.unsignedValue = static_cast<unsigned long long>(arg.signedValue);
        } else if constexpr (std::is_same_v<Decayed, char*> ||
                             std::is_same_v<Decayed, const char*>) {
            arg.kind = ShaderFmtArg::Kind::String;
            arg.textData = value ? value : "";
            arg.textSize = value ? std::strlen(value) : 0;
        } else if constexpr (std::is_pointer_v<Decayed>) {
            arg.kind = ShaderFmtArg::Kind::Pointer;
            arg.unsignedValue = static_cast<unsigned long long>(
                reinterpret_cast<std::uintptr_t>(value));
        } else if constexpr (requires { value.data(); value.size(); }) {
            const char* data = value.data();
            arg.kind = ShaderFmtArg::Kind::String;
            arg.textData = data ? data : "";
            arg.textSize = value.size();
        } else if constexpr (requires { value.data(); value.length(); }) {
            const char* data = value.data();
            arg.kind = ShaderFmtArg::Kind::String;
            arg.textData = data ? data : "";
            arg.textSize = value.length();
        } else {
            static_assert(!std::is_same_v<Decayed, Decayed>,
                "shaderFmt: unsupported argument type");
        }
        return arg;
    }

    template<typename T>
    void appendShaderFmtSnprintf(std::string& out, const char* fmt, const T value) {
        const int needed = std::snprintf(nullptr, 0, fmt, value);
        if (needed <= 0) return;
        std::string buffer(static_cast<std::size_t>(needed), '\0');
        std::snprintf(buffer.data(), buffer.size() + 1, fmt, value);
        out += buffer;
    }

    std::string shaderFmtDefaultText(const ShaderFmtArg& arg) {
        using Kind = ShaderFmtArg::Kind;
        char buffer[64];
        switch (arg.kind) {
        case Kind::Signed: {
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), arg.signedValue);
            return std::string(buffer, result.ptr);
        }
        case Kind::Unsigned: {
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), arg.unsignedValue);
            return std::string(buffer, result.ptr);
        }
        case Kind::Double: {
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), arg.doubleValue);
            return std::string(buffer, result.ptr);
        }
        case Kind::Float: {
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), arg.floatValue);
            return std::string(buffer, result.ptr);
        }
        case Kind::Bool:
            return arg.boolValue ? "true" : "false";
        case Kind::Char:
            return std::string(1, arg.charValue);
        case Kind::String:
            return std::string(arg.textData, arg.textSize);
        case Kind::Pointer: {
            const auto result = std::to_chars(buffer, buffer + sizeof(buffer), arg.unsignedValue, 16);
            return std::string("0x") + std::string(buffer, result.ptr);
        }
        }
        return {};
    }

    // Width padding using std::format's default alignment for this subset:
    // numbers right-aligned, everything else left-aligned.
    void appendShaderFmtPadded(std::string& out, std::string text,
                               const std::size_t width, const bool zeroPad,
                               const bool numeric) {
        if (width <= text.size()) {
            out += text;
            return;
        }
        const std::size_t padCount = width - text.size();
        if (!numeric) {
            out += text;
            out.append(padCount, ' ');
            return;
        }
        if (zeroPad) {
            std::size_t insertAt = 0;
            if (!text.empty() && (text[0] == '-' || text[0] == '+')) insertAt = 1;
            text.insert(insertAt, padCount, '0');
        } else {
            text.insert(0, padCount, ' ');
        }
        out += text;
    }

    void appendShaderFmtArg(std::string& out, const ShaderFmtArg& arg,
                            const char* specBegin, const char* specEnd) {
        using Kind = ShaderFmtArg::Kind;
        if (specBegin == specEnd) {
            out += shaderFmtDefaultText(arg);
            return;
        }
        bool zeroPad = false;
        std::size_t width = 0;
        int precision = -1;
        char type = 0;
        const char* p = specBegin;
        if (p < specEnd && *p == '0') {
            zeroPad = true;
            ++p;
        }
        while (p < specEnd && *p >= '0' && *p <= '9') {
            width = width * 10 + static_cast<std::size_t>(*p - '0');
            ++p;
        }
        if (p < specEnd && *p == '.') {
            ++p;
            precision = 0;
            while (p < specEnd && *p >= '0' && *p <= '9') {
                precision = precision * 10 + (*p - '0');
                ++p;
            }
        }
        if (p < specEnd) type = *p;

        std::string printfFmt = "%";
        if (zeroPad) printfFmt += '0';
        if (width > 0) printfFmt += std::to_string(width);
        if (precision >= 0) {
            printfFmt += '.';
            printfFmt += std::to_string(precision);
        }

        switch (arg.kind) {
        case Kind::Signed:
            if (type == 'x' || type == 'X' || type == 'o') {
                printfFmt += (type == 'o') ? "llo" : (type == 'X') ? "llX" : "llx";
                appendShaderFmtSnprintf(out, printfFmt.c_str(), arg.unsignedValue);
            } else if (type == 'u') {
                printfFmt += "llu";
                appendShaderFmtSnprintf(out, printfFmt.c_str(), arg.unsignedValue);
            } else {
                printfFmt += "lld";
                appendShaderFmtSnprintf(out, printfFmt.c_str(), arg.signedValue);
            }
            return;
        case Kind::Unsigned:
        case Kind::Pointer:
            if (type == 'd' || type == 'i') {
                printfFmt += "lld";
                appendShaderFmtSnprintf(out, printfFmt.c_str(), arg.signedValue);
            } else if (type == 'x' || type == 'X' || type == 'o') {
                printfFmt += (type == 'o') ? "llo" : (type == 'X') ? "llX" : "llx";
                appendShaderFmtSnprintf(out, printfFmt.c_str(), arg.unsignedValue);
            } else {
                printfFmt += "llu";
                appendShaderFmtSnprintf(out, printfFmt.c_str(), arg.unsignedValue);
            }
            return;
        case Kind::Double:
        case Kind::Float: {
            const double v = (arg.kind == Kind::Float)
                ? static_cast<double>(arg.floatValue)
                : arg.doubleValue;
            if (type == 'f' || type == 'F' || type == 'e' || type == 'E' ||
                type == 'g' || type == 'G') {
                printfFmt += type;
                appendShaderFmtSnprintf(out, printfFmt.c_str(), v);
            } else {
                appendShaderFmtPadded(out, shaderFmtDefaultText(arg), width,
                                      zeroPad, true);
            }
            return;
        }
        case Kind::Bool:
        case Kind::Char: {
            if (type == 'd' || type == 'i' || type == 'u' || type == 'x' ||
                type == 'X' || type == 'o') {
                ShaderFmtArg asInt;
                asInt.kind = Kind::Signed;
                asInt.signedValue = (arg.kind == Kind::Bool)
                    ? (arg.boolValue ? 1 : 0)
                    : static_cast<long long>(arg.charValue);
                asInt.unsignedValue =
                    static_cast<unsigned long long>(asInt.signedValue);
                appendShaderFmtArg(out, asInt, specBegin, specEnd);
            } else {
                appendShaderFmtPadded(out, shaderFmtDefaultText(arg), width,
                                      false, false);
            }
            return;
        }
        case Kind::String: {
            std::size_t count = arg.textSize;
            if (precision >= 0 &&
                static_cast<std::size_t>(precision) < count) {
                count = static_cast<std::size_t>(precision);
            }
            appendShaderFmtPadded(
                out, std::string(arg.textData, count), width, false, false);
            return;
        }
        }
    }

    std::string shaderFmtImpl(const char* fmt, const ShaderFmtArg* args,
                              const std::size_t argCount) {
        std::string out;
        std::size_t autoIndex = 0;
        for (const char* p = fmt; *p != '\0';) {
            if (*p == '{' && p[1] == '{') {
                out.push_back('{');
                p += 2;
                continue;
            }
            if (*p == '}' && p[1] == '}') {
                out.push_back('}');
                p += 2;
                continue;
            }
            if (*p != '{') {
                out.push_back(*p);
                ++p;
                continue;
            }
            const char* q = p + 1;
            std::size_t index = autoIndex;
            bool explicitIndex = false;
            if (*q >= '0' && *q <= '9') {
                explicitIndex = true;
                index = 0;
                while (*q >= '0' && *q <= '9') {
                    index = index * 10 + static_cast<std::size_t>(*q - '0');
                    ++q;
                }
            }
            const char* specBegin = q;
            const char* specEnd = q;
            if (*q == ':') {
                ++q;
                specBegin = q;
                while (*q != '\0' && *q != '}') ++q;
                specEnd = q;
            }
            if (*q == '}') ++q;
            if (!explicitIndex) ++autoIndex;
            if (index < argCount) {
                appendShaderFmtArg(out, args[index], specBegin, specEnd);
            }
            p = q;
        }
        return out;
    }

    template<typename... Args>
    std::string shaderFmt(const char* fmt, Args&&... args) {
        const ShaderFmtArg argArray[sizeof...(Args) == 0 ? 1 : sizeof...(Args)] = {
            makeShaderFmtArg(std::forward<Args>(args))...};
        return shaderFmtImpl(fmt, argArray, sizeof...(Args));
    }
    }

    std::string Pin::getDefaultValueString() const {
        if (hasDefaultValue && isInput) {
            switch (type) {
                case PinType::Float:
                    return matFloatLit(defaultValue[0]);
                case PinType::Vector2:
                    return shaderFmt("float2({0},{1})", matFloatLit(defaultValue[0]),
                                       matFloatLit(defaultValue[1]));
                case PinType::Vector3:
                    return shaderFmt("float3({0},{1},{2})", matFloatLit(defaultValue[0]),
                                       matFloatLit(defaultValue[1]), matFloatLit(defaultValue[2]));
                case PinType::Vector4:
                    return shaderFmt("float4({0},{1},{2},{3})", matFloatLit(defaultValue[0]),
                                       matFloatLit(defaultValue[1]), matFloatLit(defaultValue[2]),
                                       matFloatLit(defaultValue[3]));
                default:
                    break;
            }
        }
        switch(type) {
            case PinType::Float: return "0.0";
            case PinType::Vector2: return "float2(0.0, 0.0)";
            case PinType::Vector3: return "float3(0.0, 0.0, 0.0)";
            case PinType::Vector4: return "float4(0.0, 0.0, 0.0, 1.0)";
            case PinType::Shader: return "0";
            default: return "0";
        }
    }

    std::string sanitizeShaderId(const std::string& id) {
        constexpr std::string_view encodedPrefix = "artId_";
        static constexpr char hex[] = "0123456789abcdef";
        const auto isDigit = [](unsigned char c) {
            return c >= '0' && c <= '9';
        };
        const auto isHex = [](unsigned char c) {
            return (c >= '0' && c <= '9') ||
                   (c >= 'a' && c <= 'f') ||
                   (c >= 'A' && c <= 'F');
        };

        // Literal IDs can imitate compact byte escapes, and the numeric
        // prefix can alias IDs that already start with "n_". Retag those IDs
        // with their full byte sequence so each source ID remains distinct.
        bool needsUnambiguousEncoding = id.empty();
        if (id.size() >= 2 && id[0] == 'n' && id[1] == '_' &&
            (id.size() == 2 || isDigit(static_cast<unsigned char>(id[2])))) {
            needsUnambiguousEncoding = true;
        }
        for (std::size_t index = 0; index + 2 < id.size(); ++index) {
            if (id[index] == '_' &&
                isHex(static_cast<unsigned char>(id[index + 1])) &&
                isHex(static_cast<unsigned char>(id[index + 2]))) {
                needsUnambiguousEncoding = true;
                break;
            }
        }

        std::string out;
        out.reserve(id.size() + 2);
        for (unsigned char c : id) {
            const bool ok = (c >= 'A' && c <= 'Z') ||
                            (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '_';
            if (ok) {
                out.push_back(static_cast<char>(c));
            } else {
                // Preserve the existing compact spelling for ordinary IDs.
                out.push_back('_');
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 0x0f]);
            }
        }
        if (out.empty() || (out[0] >= '0' && out[0] <= '9')) {
            out = "n_" + out;
        }
        if (out.compare(0, encodedPrefix.size(), encodedPrefix.data(),
                        encodedPrefix.size()) == 0) {
            needsUnambiguousEncoding = true;
        }
        if (needsUnambiguousEncoding) {
            std::string encoded{encodedPrefix};
            encoded.reserve(encodedPrefix.size() + id.size() * 2u);
            for (unsigned char c : id) {
                encoded.push_back(hex[c >> 4]);
                encoded.push_back(hex[c & 0x0f]);
            }
            return encoded;
        }
        return out;
    }

    void ShaderNodeBase::addInput(const std::string& name, PinType type) {
        auto pin = std::make_unique<Pin>();
        pin->name = name;
        pin->type = type;
        pin->owner = this;
        pin->isInput = true;
        inputs.push_back(std::move(pin));
    }

    void ShaderNodeBase::addOutput(const std::string& name, PinType type) {
        auto pin = std::make_unique<Pin>();
        pin->name = name;
        pin->type = type;
        pin->owner = this;
        pin->isInput = false;
        outputs.push_back(std::move(pin));
    }

    ColorNode::ColorNode(const std::string& nodeId) {
        id = nodeId;
        name = "Color";
        addOutput("Color", PinType::Vector4);
    }

    std::string ColorNode::generateHLSL() const {
        return shaderFmt("float4 {}_out = float4({}, {}, {}, {});\n",
                           id, matFloatLit(r), matFloatLit(g), matFloatLit(b), matFloatLit(a));
    }

    OutputNode::OutputNode(const std::string& nodeId) {
        id = nodeId;
        name = "Output";
        addInput("Surface", PinType::Vector4);
    }

    std::string OutputNode::generateHLSL() const {
        return shaderFmt("return {};\n", inputs[0]->name); // Simplified for prototype
    }

    AddNode::AddNode(const std::string& nodeId) {
        id = nodeId;
        name = "Add";
        addInput("A", PinType::Vector4);
        addInput("B", PinType::Vector4);
        addOutput("Result", PinType::Vector4);
    }

    ValueNode::ValueNode(const std::string& nodeId, float v) {
        id = nodeId;
        name = "Value";
        value = v;
        addOutput("Value", PinType::Float);
    }

    RGBNode::RGBNode(const std::string& nodeId) {
        id = nodeId;
        name = "RGB";
        addOutput("Color", PinType::Vector4);
    }

    TexCoordNode::TexCoordNode(const std::string& nodeId) {
        id = nodeId;
        name = "Texture Coordinate";
        addOutput("UV", PinType::Vector2);
        addOutput("UV1", PinType::Vector2);
        addOutput("UV3", PinType::Vector3);
    }

    GeometryNode::GeometryNode(const std::string& nodeId) {
        id = nodeId;
        name = "Geometry";
        addOutput("Position", PinType::Vector3);
        addOutput("Normal", PinType::Vector3);
        addOutput("Incoming", PinType::Vector3);
    }

    FresnelNode::FresnelNode(const std::string& nodeId) {
        id = nodeId;
        name = "Fresnel";
        addInput("IOR", PinType::Float);
        addInput("Normal", PinType::Vector3);
        addOutput("Fac", PinType::Float);
    }

    LayerWeightNode::LayerWeightNode(const std::string& nodeId) {
        id = nodeId;
        name = "Layer Weight";
        addInput("Blend", PinType::Float);
        addInput("Normal", PinType::Vector3);
        addOutput("Fresnel", PinType::Float);
        addOutput("Facing", PinType::Float);
    }

    BlackbodyNode::BlackbodyNode(const std::string& nodeId) {
        id = nodeId;
        name = "Blackbody";
        addInput("Temperature", PinType::Float);
        addOutput("Color", PinType::Vector4);
    }

    ImageTextureNode::ImageTextureNode(const std::string& nodeId, Slot s) {
        id = nodeId;
        name = "Image Texture";
        slot = s;
        addInput("UV", PinType::Vector2);
        addOutput("Color", PinType::Vector4);
        addOutput("Alpha", PinType::Float);
    }

    NoiseTextureNode::NoiseTextureNode(const std::string& nodeId) {
        id = nodeId;
        name = "Noise Texture";
        addInput("Vector", PinType::Vector2);
        addInput("Scale", PinType::Float);
        addOutput("Fac", PinType::Float);
        addOutput("Color", PinType::Vector4);
    }

    VoronoiTextureNode::VoronoiTextureNode(const std::string& nodeId) {
        id = nodeId;
        name = "Voronoi Texture";
        addInput("Vector", PinType::Vector2);
        addInput("Scale", PinType::Float);
        addOutput("Distance", PinType::Float);
        addOutput("Color", PinType::Vector4);
    }

    CheckerTextureNode::CheckerTextureNode(const std::string& nodeId) {
        id = nodeId;
        name = "Checker Texture";
        addInput("Vector", PinType::Vector3);
        addInput("Color1", PinType::Vector4);
        addInput("Color2", PinType::Vector4);
        addInput("Scale", PinType::Float);
        addOutput("Color", PinType::Vector4);
        addOutput("Fac", PinType::Float);

        inputs[1]->defaultValue[0] = 0.8f;
        inputs[1]->defaultValue[1] = 0.8f;
        inputs[1]->defaultValue[2] = 0.8f;
        inputs[1]->defaultValue[3] = 1.0f;
        inputs[1]->hasDefaultValue = true;
        inputs[2]->defaultValue[0] = 0.2f;
        inputs[2]->defaultValue[1] = 0.2f;
        inputs[2]->defaultValue[2] = 0.2f;
        inputs[2]->defaultValue[3] = 1.0f;
        inputs[2]->hasDefaultValue = true;
        inputs[3]->defaultValue[0] = 5.0f;
        inputs[3]->hasDefaultValue = true;
    }

    GradientTextureNode::GradientTextureNode(const std::string& nodeId) {
        id = nodeId;
        name = "Gradient Texture";
        addInput("Vector", PinType::Vector3);
        addOutput("Color", PinType::Vector4);
        addOutput("Fac", PinType::Float);
    }

    MixRGBNode::MixRGBNode(const std::string& nodeId, Blend b) {
        id = nodeId;
        name = "Mix";
        blend = b;
        addInput("Fac", PinType::Float);
        addInput("Color1", PinType::Vector4);
        addInput("Color2", PinType::Vector4);
        addOutput("Color", PinType::Vector4);
    }

    ColorRampNode::ColorRampNode(const std::string& nodeId) {
        id = nodeId;
        name = "Color Ramp";
        stops.push_back(Stop{0.0f, 0.0f, 0.0f, 0.0f, 1.0f});
        stops.push_back(Stop{1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
        addInput("Fac", PinType::Float);
        addOutput("Color", PinType::Vector4);
        addOutput("Alpha", PinType::Float);
    }

    MathNode::MathNode(const std::string& nodeId, Op operation) {
        id = nodeId;
        name = "Math";
        op = operation;
        addInput("A", PinType::Vector4);
        addInput("B", PinType::Vector4);
        addInput("Fac", PinType::Float);
        addOutput("Value", PinType::Vector4);
    }

    PrincipledBSDFNode::PrincipledBSDFNode(const std::string& nodeId) {
        id = nodeId;
        name = "Principled BSDF";
        addInput("BaseColor", PinType::Vector4);
        addInput("Metallic", PinType::Float);
        addInput("Roughness", PinType::Float);
        addInput("Specular", PinType::Float);
        addInput("IOR", PinType::Float);
        addInput("Transmission", PinType::Float);
        addInput("ThinWall", PinType::Float);
        addInput("Coat", PinType::Float);
        addInput("CoatRoughness", PinType::Float);
        addInput("CoatIOR", PinType::Float);
        addInput("CoatTint", PinType::Vector4);
        addInput("CoatNormalStrength", PinType::Float);
        addInput("Sheen", PinType::Float);
        addInput("SheenRoughness", PinType::Float);
        addInput("SheenTint", PinType::Vector4);
        addInput("Subsurface", PinType::Float);
        addInput("SubsurfaceColor", PinType::Vector4);
        addInput("SubsurfaceRadius", PinType::Vector3);
        addInput("SubsurfaceRoughness", PinType::Float);
        addInput("SubsurfaceIOR", PinType::Float);
        addInput("SubsurfaceAnisotropy", PinType::Float);
        addInput("SpecularTint", PinType::Vector4);
        addInput("ThinFilmThickness", PinType::Float);
        addInput("ThinFilmIOR", PinType::Float);
        addInput("Anisotropy", PinType::Float);
        addInput("AnisotropyRotation", PinType::Float);
        addInput("EmissionColor", PinType::Vector4);
        addInput("EmissionStrength", PinType::Float);
        addInput("Alpha", PinType::Float);
        addInput("Normal", PinType::Vector3);
        // Occlusion has no Blender Principled counterpart; phase-1 extension
        // that feeds the renderer's AO term.
        addInput("Occlusion", PinType::Float);
        addInput("Normal UV", PinType::Vector2);
        addOutput("BSDF", PinType::Shader);
    }

    DiffuseBSDFNode::DiffuseBSDFNode(const std::string& nodeId) {
        id = nodeId;
        name = "Diffuse BSDF";
        addInput("Color", PinType::Vector4);
        addInput("Roughness", PinType::Float);
        addInput("Normal", PinType::Vector3);
        addInput("Normal UV", PinType::Vector2);
        addOutput("BSDF", PinType::Shader);
    }

    GlossyBSDFNode::GlossyBSDFNode(const std::string& nodeId) {
        id = nodeId;
        name = "Glossy BSDF";
        addInput("Color", PinType::Vector4);
        addInput("Roughness", PinType::Float);
        addInput("Anisotropy", PinType::Float);
        addInput("Rotation", PinType::Float);
        addInput("Normal", PinType::Vector3);
        addInput("Normal UV", PinType::Vector2);
        addOutput("BSDF", PinType::Shader);
    }

    GlassBSDFNode::GlassBSDFNode(const std::string& nodeId) {
        id = nodeId;
        name = "Glass BSDF";
        addInput("Color", PinType::Vector4);
        addInput("Roughness", PinType::Float);
        addInput("IOR", PinType::Float);
        addInput("Normal", PinType::Vector3);
        addInput("Normal UV", PinType::Vector2);
        addOutput("BSDF", PinType::Shader);

        inputs[0]->defaultValue[0] = 1.0f;
        inputs[0]->defaultValue[1] = 1.0f;
        inputs[0]->defaultValue[2] = 1.0f;
        inputs[0]->defaultValue[3] = 1.0f;
        inputs[0]->hasDefaultValue = true;
        inputs[1]->defaultValue[0] = 0.0f;
        inputs[1]->hasDefaultValue = true;
        inputs[2]->defaultValue[0] = 1.5f;
        inputs[2]->hasDefaultValue = true;
    }

    HoldoutNode::HoldoutNode(const std::string& nodeId) {
        id = nodeId;
        name = "Holdout";
        addOutput("Holdout", PinType::Shader);
    }

    EmissionNode::EmissionNode(const std::string& nodeId) {
        id = nodeId;
        name = "Emission";
        addInput("Color", PinType::Vector4);
        addInput("Strength", PinType::Float);
        addOutput("Emission", PinType::Shader);
    }

    MixShaderNode::MixShaderNode(const std::string& nodeId) {
        id = nodeId;
        name = "Mix Shader";
        addInput("Fac", PinType::Float);
        addInput("A", PinType::Shader);
        addInput("B", PinType::Shader);
        addOutput("Shader", PinType::Shader);
    }

    MaterialOutputNode::MaterialOutputNode(const std::string& nodeId) {
        id = nodeId;
        name = "Material Output";
        addInput("Surface", PinType::Shader);
        addInput("Displacement", PinType::Vector3);
    }

    NormalMapNode::NormalMapNode(const std::string& nodeId) {
        id = nodeId;
        name = "Normal Map";
        addInput("Strength", PinType::Float);
        addInput("Color", PinType::Vector4);
        addInput("UV", PinType::Vector2);
        addOutput("Normal", PinType::Vector3);
    }

    BumpNode::BumpNode(const std::string& nodeId) {
        id = nodeId;
        name = "Bump";
        addInput("Strength", PinType::Float);
        addInput("Distance", PinType::Float);
        addInput("Height", PinType::Float);
        addInput("Normal", PinType::Vector3);
        addOutput("Normal", PinType::Vector3);
    }

    InvertNode::InvertNode(const std::string& nodeId) {
        id = nodeId;
        name = "Invert";
        addInput("Fac", PinType::Float);
        addInput("Color", PinType::Vector4);
        addOutput("Color", PinType::Vector4);
    }

    GammaNode::GammaNode(const std::string& nodeId) {
        id = nodeId;
        name = "Gamma";
        addInput("Gamma", PinType::Float);
        addInput("Color", PinType::Vector4);
        addOutput("Color", PinType::Vector4);
    }

    HueSatValNode::HueSatValNode(const std::string& nodeId) {
        id = nodeId;
        name = "Hue Saturation Value";
        addInput("Hue", PinType::Float);
        addInput("Saturation", PinType::Float);
        addInput("Value", PinType::Float);
        addInput("Fac", PinType::Float);
        addInput("Color", PinType::Vector4);
        addOutput("Color", PinType::Vector4);
    }

    LuminanceNode::LuminanceNode(const std::string& nodeId) {
        id = nodeId;
        name = "Luminance";
        addInput("Color", PinType::Vector4);
        addOutput("Val", PinType::Float);
    }

    SeparateColorNode::SeparateColorNode(const std::string& nodeId, Mode mode)
        : mode(mode) {
        id = nodeId;
        name = "Separate Color";
        addInput("Color", PinType::Vector4);
        configureOutputs();
    }

    void SeparateColorNode::configureOutputs() {
        outputs.clear();
        switch (mode) {
            case Mode::RGB:
                addOutput("R", PinType::Float);
                addOutput("G", PinType::Float);
                addOutput("B", PinType::Float);
                break;
            case Mode::HSV:
                addOutput("H", PinType::Float);
                addOutput("S", PinType::Float);
                addOutput("V", PinType::Float);
                break;
            case Mode::HSL:
                addOutput("H", PinType::Float);
                addOutput("S", PinType::Float);
                addOutput("L", PinType::Float);
                break;
        }
        addOutput("A", PinType::Float);
    }

    CombineColorNode::CombineColorNode(const std::string& nodeId, Mode mode)
        : mode(mode) {
        id = nodeId;
        name = "Combine Color";
        addOutput("Color", PinType::Vector4);
        configureInputs();
    }

    void CombineColorNode::configureInputs() {
        inputs.clear();
        switch (mode) {
            case Mode::RGB:
                addInput("R", PinType::Float);
                addInput("G", PinType::Float);
                addInput("B", PinType::Float);
                break;
            case Mode::HSV:
                addInput("H", PinType::Float);
                addInput("S", PinType::Float);
                addInput("V", PinType::Float);
                break;
            case Mode::HSL:
                addInput("H", PinType::Float);
                addInput("S", PinType::Float);
                addInput("L", PinType::Float);
                break;
        }
        addInput("Alpha", PinType::Float);
        inputs.back()->defaultValue[0] = 1.0f;
        inputs.back()->hasDefaultValue = true;
    }

    SeparateXYZNode::SeparateXYZNode(const std::string& nodeId) {
        id = nodeId;
        name = "Separate XYZ";
        addInput("Vector", PinType::Vector3);
        addOutput("X", PinType::Float);
        addOutput("Y", PinType::Float);
        addOutput("Z", PinType::Float);
    }

    CombineXYZNode::CombineXYZNode(const std::string& nodeId) {
        id = nodeId;
        name = "Combine XYZ";
        addInput("X", PinType::Float);
        addInput("Y", PinType::Float);
        addInput("Z", PinType::Float);
        addOutput("Vector", PinType::Vector3);
    }

    Vector3ScaleNode::Vector3ScaleNode(const std::string& nodeId) {
        id = nodeId;
        name = "Vector Math Scale";
        addInput("Vector", PinType::Vector3);
        addInput("Scale", PinType::Float);
        addOutput("Vector", PinType::Vector3);
        inputs[0]->hasDefaultValue = true;
        inputs[1]->defaultValue[0] = 1.0f;
        inputs[1]->hasDefaultValue = true;
    }

    Vector3DotNode::Vector3DotNode(const std::string& nodeId) {
        id = nodeId;
        name = "Vector Math Dot Product";
        addInput("A", PinType::Vector3);
        addInput("B", PinType::Vector3);
        addOutput("Value", PinType::Float);
        inputs[0]->hasDefaultValue = true;
        inputs[1]->hasDefaultValue = true;
    }

    Vector3CrossNode::Vector3CrossNode(const std::string& nodeId) {
        id = nodeId;
        name = "Vector Math Cross Product";
        addInput("A", PinType::Vector3);
        addInput("B", PinType::Vector3);
        addOutput("Vector", PinType::Vector3);
        inputs[0]->hasDefaultValue = true;
        inputs[1]->hasDefaultValue = true;
    }

    Vector3DistanceNode::Vector3DistanceNode(const std::string& nodeId) {
        id = nodeId;
        name = "Vector Math Distance";
        addInput("A", PinType::Vector3);
        addInput("B", PinType::Vector3);
        addOutput("Value", PinType::Float);
        inputs[0]->hasDefaultValue = true;
        inputs[1]->hasDefaultValue = true;
    }

    Vector3LengthNode::Vector3LengthNode(const std::string& nodeId) {
        id = nodeId;
        name = "Vector Math Length";
        addInput("Vector", PinType::Vector3);
        addOutput("Value", PinType::Float);
        inputs[0]->hasDefaultValue = true;
    }

    Vector3NormalizeNode::Vector3NormalizeNode(const std::string& nodeId) {
        id = nodeId;
        name = "Vector Math Normalize";
        addInput("Vector", PinType::Vector3);
        addOutput("Vector", PinType::Vector3);
        inputs[0]->hasDefaultValue = true;
    }

    VectorMathNode::VectorMathNode(const std::string& nodeId, Op operation) {
        id = nodeId;
        name = "Vector Math";
        const int operationIndex = static_cast<int>(operation);
        operation_ = operationIndex >= static_cast<int>(Op::Add) &&
                             operationIndex <= static_cast<int>(Op::Tangent)
                         ? operation
                         : Op::Add;
        configurePins();
    }

    VectorMathNode::Op VectorMathNode::operation() const noexcept {
        return operation_;
    }

    void VectorMathNode::configurePins() {
        struct SocketSpec {
            const char* name = nullptr;
            PinType type = PinType::Float;
            float defaultValue = 0.0f;
        };
        std::array<SocketSpec, 4> inputSpecs{};
        std::size_t inputCount = 0;
        const auto addVectorSpec = [&](const char* name) {
            inputSpecs[inputCount++] = SocketSpec{name, PinType::Vector3, 0.0f};
        };
        const auto addFloatSpec = [&](const char* name, float value) {
            inputSpecs[inputCount++] = SocketSpec{name, PinType::Float, value};
        };

        switch (operation_) {
            case Op::Add:
            case Op::Subtract:
            case Op::Multiply:
            case Op::Dot:
            case Op::Cross:
            case Op::Distance:
            case Op::Divide:
            case Op::Project:
            case Op::Reflect:
            case Op::Minimum:
            case Op::Maximum:
            case Op::Modulo:
                addVectorSpec("Vector");
                addVectorSpec("Vector 2");
                break;
            case Op::Power:
                addVectorSpec("Base");
                addVectorSpec("Exponent");
                break;
            case Op::MultiplyAdd:
                addVectorSpec("Vector");
                addVectorSpec("Multiplier");
                addVectorSpec("Addend");
                break;
            case Op::Scale:
                addVectorSpec("Vector");
                addFloatSpec("Scale", 1.0f);
                break;
            case Op::Refract:
                addVectorSpec("Vector");
                addVectorSpec("Vector 2");
                addFloatSpec("IOR", 1.0f);
                break;
            case Op::Faceforward:
                addVectorSpec("Vector");
                addVectorSpec("Incident");
                addVectorSpec("Reference");
                break;
            case Op::Wrap:
                addVectorSpec("Vector");
                addVectorSpec("Max");
                addVectorSpec("Min");
                break;
            case Op::Snap:
                addVectorSpec("Vector");
                addVectorSpec("Increment");
                break;
            case Op::Length:
            case Op::Normalize:
            case Op::Absolute:
            case Op::Sign:
            case Op::Round:
            case Op::Floor:
            case Op::Ceil:
            case Op::Fraction:
            case Op::Sine:
            case Op::Cosine:
            case Op::Tangent:
                addVectorSpec("Vector");
                break;
        }

        const auto hasSpec = [](const auto& specs, std::size_t count,
                                const Pin* pin) {
            return pin && std::any_of(
                specs.begin(), specs.begin() + count,
                [pin](const SocketSpec& spec) {
                    return spec.name && pin->name == spec.name &&
                           spec.type == pin->type;
                });
        };
        for (std::size_t i = 0; i < inputCount; ++i) {
            const SocketSpec& spec = inputSpecs[i];
            if (i >= inputs.size()) {
                addInput(spec.name, spec.type);
                inputs.back()->defaultValue[0] = spec.defaultValue;
                inputs.back()->hasDefaultValue = true;
                continue;
            }
            if (inputs[i] && inputs[i]->type == spec.type) {
                inputs[i]->name = spec.name;
                continue;
            }
            addInput(spec.name, spec.type);
            inputs[i] = std::move(inputs.back());
            inputs.pop_back();
            inputs[i]->defaultValue[0] = spec.defaultValue;
            inputs[i]->hasDefaultValue = true;
        }
        while (inputs.size() > inputCount) {
            inputs.pop_back();
        }

        std::array<SocketSpec, 1> outputSpecs{};
        std::size_t outputCount = 0;
        switch (operation_) {
            case Op::Dot:
            case Op::Distance:
            case Op::Length:
                outputSpecs[outputCount++] =
                    SocketSpec{"Value", PinType::Float, 0.0f};
                break;
            case Op::Add:
            case Op::Subtract:
            case Op::Multiply:
            case Op::Scale:
            case Op::Cross:
            case Op::Normalize:
            case Op::Divide:
            case Op::MultiplyAdd:
            case Op::Project:
            case Op::Reflect:
            case Op::Refract:
            case Op::Faceforward:
            case Op::Absolute:
            case Op::Power:
            case Op::Sign:
            case Op::Minimum:
            case Op::Maximum:
            case Op::Round:
            case Op::Floor:
            case Op::Ceil:
            case Op::Fraction:
            case Op::Modulo:
            case Op::Wrap:
            case Op::Snap:
            case Op::Sine:
            case Op::Cosine:
            case Op::Tangent:
                outputSpecs[outputCount++] =
                    SocketSpec{"Vector", PinType::Vector3, 0.0f};
                break;
        }
        for (auto it = outputs.begin(); it != outputs.end();) {
            if (!hasSpec(outputSpecs, outputCount, it->get())) {
                it = outputs.erase(it);
            } else {
                ++it;
            }
        }
        for (std::size_t i = 0; i < outputCount; ++i) {
            const SocketSpec& spec = outputSpecs[i];
            const bool exists = std::any_of(
                outputs.begin(), outputs.end(), [&](const auto& output) {
                    return output && output->name == spec.name &&
                           output->type == spec.type;
                });
            if (!exists) {
                addOutput(spec.name, spec.type);
            }
        }
    }

    MappingNode::MappingNode(const std::string& nodeId) {
        id = nodeId;
        name = "Mapping";
        addInput("Vector", PinType::Vector2);
        addInput("Location", PinType::Vector2);
        addInput("Rotation", PinType::Float);
        addInput("Scale", PinType::Vector2);
        addOutput("Vector", PinType::Vector2);
    }

    Mapping3DNode::Mapping3DNode(const std::string& nodeId, Type type)
        : mappingType(type) {
        id = nodeId;
        name = "Mapping 3D";
        configurePins();
    }

    void Mapping3DNode::configurePins() {
        inputs.clear();
        outputs.clear();
        addInput("Vector", PinType::Vector3);
        if (mappingType == Type::Point || mappingType == Type::Texture) {
            addInput("Location", PinType::Vector3);
            for (size_t lane = 0; lane < 3u; ++lane) {
                inputs.back()->defaultValue[lane] = locationDefault[lane];
            }
            inputs.back()->hasDefaultValue = true;
        }
        addInput("Rotation", PinType::Vector3);
        addInput("Scale", PinType::Vector3);
        for (size_t lane = 0; lane < 3u; ++lane) {
            inputs[inputs.size() - 2u]->defaultValue[lane] = 0.0f;
            inputs.back()->defaultValue[lane] = 1.0f;
        }
        inputs[inputs.size() - 2u]->hasDefaultValue = true;
        inputs.back()->hasDefaultValue = true;
        addOutput("Vector", PinType::Vector3);
    }

    std::string Mapping3DNode::generateHLSL() const {
        return shaderFmt("// Mapping 3D node {} (material-graph only)\n", id);
    }

    MapRangeNode::MapRangeNode(const std::string& nodeId) {
        id = nodeId;
        name = "Map Range";
        addInput("Value", PinType::Float);
        addInput("FromMin", PinType::Float);
        addInput("FromMax", PinType::Float);
        addInput("ToMin", PinType::Float);
        addInput("ToMax", PinType::Float);
        addInput("Steps", PinType::Float);
        addOutput("Result", PinType::Float);
    }

    ClampNode::ClampNode(const std::string& nodeId) {
        id = nodeId;
        name = "Clamp";
        addInput("Value", PinType::Float);
        addInput("Min", PinType::Float);
        addInput("Max", PinType::Float);
        addOutput("Result", PinType::Float);
    }
    
    std::string AddNode::generateHLSL() const {
        return shaderFmt("float4 {}_out = {}A + {}B;\n", id, id, id);
    }

    // Legacy single-function path does not understand BSDF bundles; these
    // nodes only participate in compileMaterialGraph().
    std::string ValueNode::generateHLSL() const {
        return shaderFmt("// Value node {} (material-graph only)\n", id);
    }

    std::string RGBNode::generateHLSL() const {
        return shaderFmt("// RGB node {} (material-graph only)\n", id);
    }

    std::string TexCoordNode::generateHLSL() const {
        return shaderFmt("// TexCoord node {} (material-graph only)\n", id);
    }

    std::string GeometryNode::generateHLSL() const {
        return shaderFmt("// Geometry node {} (material-graph only)\n", id);
    }

    std::string FresnelNode::generateHLSL() const {
        return shaderFmt("// Fresnel node {} (material-graph only)\n", id);
    }

    std::string LayerWeightNode::generateHLSL() const {
        return shaderFmt("// Layer Weight node {} (material-graph only)\n", id);
    }

    std::string BlackbodyNode::generateHLSL() const {
        return shaderFmt("// Blackbody node {} (material-graph only)\n", id);
    }

    std::string ImageTextureNode::generateHLSL() const {
        return shaderFmt("// Image Texture node {} (material-graph only)\n", id);
    }

    std::string NoiseTextureNode::generateHLSL() const {
        return shaderFmt("// Noise Texture node {} (material-graph only)\n", id);
    }

    std::string VoronoiTextureNode::generateHLSL() const {
        return shaderFmt("// Voronoi Texture node {} (material-graph only)\n", id);
    }

    std::string CheckerTextureNode::generateHLSL() const {
        return shaderFmt("// Checker Texture node {} (material-graph only)\n", id);
    }

    std::string GradientTextureNode::generateHLSL() const {
        return shaderFmt("// Gradient Texture node {} (material-graph only)\n", id);
    }

    std::string MixRGBNode::generateHLSL() const {
        return shaderFmt("// Mix node {} (material-graph only)\n", id);
    }

    std::string ColorRampNode::generateHLSL() const {
        return shaderFmt("// Color Ramp node {} (material-graph only)\n", id);
    }

    std::string MathNode::generateHLSL() const {
        return shaderFmt("// Math node {} (material-graph only)\n", id);
    }

    std::string PrincipledBSDFNode::generateHLSL() const {
        return shaderFmt("// Principled BSDF node {} (material-graph only)\n", id);
    }

    std::string DiffuseBSDFNode::generateHLSL() const {
        return shaderFmt("// Diffuse BSDF node {} (material-graph only)\n", id);
    }

    std::string GlossyBSDFNode::generateHLSL() const {
        return shaderFmt("// Glossy BSDF node {} (material-graph only)\n", id);
    }

    std::string GlassBSDFNode::generateHLSL() const {
        return shaderFmt("// Glass BSDF node {} (material-graph only)\n", id);
    }

    std::string HoldoutNode::generateHLSL() const {
        return shaderFmt("// Holdout node {} (material-graph only)\n", id);
    }

    std::string EmissionNode::generateHLSL() const {
        return shaderFmt("// Emission node {} (material-graph only)\n", id);
    }

    std::string MixShaderNode::generateHLSL() const {
        return shaderFmt("// Mix Shader node {} (material-graph only)\n", id);
    }

    std::string MaterialOutputNode::generateHLSL() const {
        return shaderFmt("// Material Output node {} (material-graph only)\n", id);
    }

    std::string NormalMapNode::generateHLSL() const {
        return shaderFmt("// Normal Map node {} (material-graph only)\n", id);
    }

    std::string BumpNode::generateHLSL() const {
        return shaderFmt("// Bump node {} (material-graph only)\n", id);
    }

    std::string InvertNode::generateHLSL() const {
        return shaderFmt("// Invert node {} (material-graph only)\n", id);
    }

    std::string GammaNode::generateHLSL() const {
        return shaderFmt("// Gamma node {} (material-graph only)\n", id);
    }

    std::string HueSatValNode::generateHLSL() const {
        return shaderFmt("// Hue Saturation Value node {} (material-graph only)\n", id);
    }

    std::string LuminanceNode::generateHLSL() const {
        return shaderFmt("// Luminance node {} (material-graph only)\n", id);
    }

    std::string SeparateColorNode::generateHLSL() const {
        return shaderFmt("// Separate Color node {} (material-graph only)\n", id);
    }

    std::string CombineColorNode::generateHLSL() const {
        return shaderFmt("// Combine Color node {} (material-graph only)\n", id);
    }

    std::string SeparateXYZNode::generateHLSL() const {
        return shaderFmt("// Separate XYZ node {} (material-graph only)\n", id);
    }

    std::string CombineXYZNode::generateHLSL() const {
        return shaderFmt("// Combine XYZ node {} (material-graph only)\n", id);
    }

    std::string Vector3ScaleNode::generateHLSL() const {
        return shaderFmt("// Vector Math Scale node {} (material-graph only)\n", id);
    }

    std::string Vector3DotNode::generateHLSL() const {
        return shaderFmt("// Vector Math Dot Product node {} (material-graph only)\n", id);
    }

    std::string Vector3CrossNode::generateHLSL() const {
        return shaderFmt("// Vector Math Cross Product node {} (material-graph only)\n", id);
    }

    std::string Vector3DistanceNode::generateHLSL() const {
        return shaderFmt("// Vector Math Distance node {} (material-graph only)\n", id);
    }

    std::string Vector3LengthNode::generateHLSL() const {
        return shaderFmt("// Vector Math Length node {} (material-graph only)\n", id);
    }

    std::string Vector3NormalizeNode::generateHLSL() const {
        return shaderFmt("// Vector Math Normalize node {} (material-graph only)\n", id);
    }

    std::string VectorMathNode::generateHLSL() const {
        return shaderFmt("// Vector Math node {} (material-graph only)\n", id);
    }

    std::string MappingNode::generateHLSL() const {
        return shaderFmt("// Mapping node {} (material-graph only)\n", id);
    }

    std::string MapRangeNode::generateHLSL() const {
        return shaderFmt("// Map Range node {} (material-graph only)\n", id);
    }

    std::string ClampNode::generateHLSL() const {
        return shaderFmt("// Clamp node {} (material-graph only)\n", id);
    }

    ShaderNodeBase* NodeGraph::addNode(std::unique_ptr<ShaderNodeBase> node) {
        nodes.push_back(std::move(node));
        return nodes.back().get();
    }

    bool NodeGraph::setVectorMathOperation(VectorMathNode* node,
                                          VectorMathNode::Op operation) {
        if (!node) {
            return false;
        }
        const int operationIndex = static_cast<int>(operation);
        if (operationIndex < static_cast<int>(VectorMathNode::Op::Add) ||
            operationIndex > static_cast<int>(VectorMathNode::Op::Tangent)) {
            return false;
        }
        const bool owned = std::any_of(
            nodes.begin(), nodes.end(), [node](const auto& candidate) {
                return candidate.get() == node;
            });
        if (!owned) {
            return false;
        }
        if (node->operation_ == operation) {
            return true;
        }

        const VectorMathNode newLayout(node->id, operation);
        const auto hasCompatibleSocket = [](const auto& existingSockets,
                                            const auto& newSockets,
                                            const Pin* existing) {
            for (std::size_t index = 0; index < existingSockets.size(); ++index) {
                if (existingSockets[index].get() == existing) {
                    return index < newSockets.size() && newSockets[index] &&
                           newSockets[index]->type == existing->type;
                }
            }
            return false;
        };
        for (auto it = links.begin(); it != links.end();) {
            const Link* link = it->get();
            if (!link) {
                ++it;
                continue;
            }
            bool compatible = true;
            if (link->fromPin && link->fromPin->owner == node) {
                compatible = hasCompatibleSocket(node->outputs,
                                                 newLayout.outputs,
                                                 link->fromPin);
            }
            if (compatible && link->toPin && link->toPin->owner == node) {
                compatible = hasCompatibleSocket(node->inputs,
                                                 newLayout.inputs,
                                                 link->toPin);
            }
            if (!compatible) {
                it = links.erase(it);
            } else {
                ++it;
            }
        }

        node->operation_ = operation;
        node->configurePins();
        return true;
    }

    bool NodeGraph::setMapping3DType(Mapping3DNode* node,
                                     Mapping3DNode::Type type) {
        if (!node) {
            return false;
        }
        const int typeIndex = static_cast<int>(type);
        if (typeIndex < static_cast<int>(Mapping3DNode::Type::Point) ||
            typeIndex > static_cast<int>(Mapping3DNode::Type::Normal)) {
            return false;
        }
        const bool owned = std::any_of(
            nodes.begin(), nodes.end(), [node](const auto& candidate) {
                return candidate.get() == node;
            });
        if (!owned) {
            return false;
        }
        if (node->mappingType == type) {
            return true;
        }

        for (const auto& input : node->inputs) {
            if (input && input->name == "Location" &&
                input->type == PinType::Vector3 && input->hasDefaultValue) {
                for (size_t lane = 0; lane < 3u; ++lane) {
                    node->locationDefault[lane] = input->defaultValue[lane];
                }
                break;
            }
        }

        Mapping3DNode newLayout(node->id, type);
        newLayout.locationDefault = node->locationDefault;
        for (const auto& newInput : newLayout.inputs) {
            if (!newInput) {
                continue;
            }
            for (const auto& oldInput : node->inputs) {
                if (!oldInput || oldInput->name != newInput->name ||
                    oldInput->type != newInput->type) {
                    continue;
                }
                for (size_t lane = 0; lane < 4u; ++lane) {
                    newInput->defaultValue[lane] = oldInput->defaultValue[lane];
                }
                newInput->hasDefaultValue = oldInput->hasDefaultValue;
                break;
            }
        }
        for (const auto& input : newLayout.inputs) {
            if (input && input->name == "Location") {
                for (size_t lane = 0; lane < 3u; ++lane) {
                    input->defaultValue[lane] = node->locationDefault[lane];
                }
                input->hasDefaultValue = true;
                break;
            }
        }

        const auto findReplacement = [](const auto& sockets,
                                        const Pin* existing) -> Pin* {
            if (!existing) {
                return nullptr;
            }
            for (const auto& socket : sockets) {
                if (socket && socket->name == existing->name &&
                    socket->type == existing->type) {
                    return socket.get();
                }
            }
            return nullptr;
        };
        for (auto it = links.begin(); it != links.end();) {
            Link* link = it->get();
            if (!link) {
                it = links.erase(it);
                continue;
            }
            Pin* replacementFrom = link->fromPin;
            Pin* replacementTo = link->toPin;
            bool compatible = true;
            if (link->fromPin && link->fromPin->owner == node) {
                replacementFrom = findReplacement(newLayout.outputs, link->fromPin);
                compatible = replacementFrom != nullptr;
            }
            if (compatible && link->toPin && link->toPin->owner == node) {
                replacementTo = findReplacement(newLayout.inputs, link->toPin);
                compatible = replacementTo != nullptr;
            }
            if (!compatible) {
                it = links.erase(it);
                continue;
            }
            link->fromPin = replacementFrom;
            link->toPin = replacementTo;
            ++it;
        }

        node->mappingType = type;
        node->inputs = std::move(newLayout.inputs);
        node->outputs = std::move(newLayout.outputs);
        for (const auto& input : node->inputs) {
            if (input) {
                input->owner = node;
            }
        }
        for (const auto& output : node->outputs) {
            if (output) {
                output->owner = node;
            }
        }
        return true;
    }

    bool NodeGraph::setSeparateColorMode(SeparateColorNode* node,
                                         SeparateColorNode::Mode mode) {
        if (!node) {
            return false;
        }
        const int modeIndex = static_cast<int>(mode);
        if (modeIndex < static_cast<int>(SeparateColorNode::Mode::RGB) ||
            modeIndex > static_cast<int>(SeparateColorNode::Mode::HSL)) {
            return false;
        }
        const bool owned = std::any_of(
            nodes.begin(), nodes.end(), [node](const auto& candidate) {
                return candidate.get() == node;
            });
        if (!owned) {
            return false;
        }
        if (node->mode == mode) {
            return true;
        }

        SeparateColorNode newLayout(node->id, mode);
        for (auto it = links.begin(); it != links.end();) {
            Link* link = it->get();
            if (!link || !link->fromPin || link->fromPin->owner != node) {
                ++it;
                continue;
            }
            std::size_t outputIndex = node->outputs.size();
            for (std::size_t index = 0; index < node->outputs.size(); ++index) {
                if (node->outputs[index].get() == link->fromPin) {
                    outputIndex = index;
                    break;
                }
            }
            if (outputIndex < newLayout.outputs.size() &&
                newLayout.outputs[outputIndex] &&
                newLayout.outputs[outputIndex]->type == link->fromPin->type) {
                link->fromPin = newLayout.outputs[outputIndex].get();
                ++it;
            } else {
                it = links.erase(it);
            }
        }

        node->mode = mode;
        node->outputs = std::move(newLayout.outputs);
        for (const auto& output : node->outputs) {
            if (output) {
                output->owner = node;
            }
        }
        return true;
    }

    bool NodeGraph::setCombineColorMode(CombineColorNode* node,
                                        CombineColorNode::Mode mode) {
        if (!node) {
            return false;
        }
        const int modeIndex = static_cast<int>(mode);
        if (modeIndex < static_cast<int>(CombineColorNode::Mode::RGB) ||
            modeIndex > static_cast<int>(CombineColorNode::Mode::HSL)) {
            return false;
        }
        const bool owned = std::any_of(
            nodes.begin(), nodes.end(), [node](const auto& candidate) {
                return candidate.get() == node;
            });
        if (!owned) {
            return false;
        }
        if (node->mode == mode) {
            return true;
        }

        CombineColorNode newLayout(node->id, mode);
        for (std::size_t index = 0;
             index < node->inputs.size() && index < newLayout.inputs.size();
             ++index) {
            if (!node->inputs[index] || !newLayout.inputs[index]) {
                continue;
            }
            for (std::size_t lane = 0; lane < 4u; ++lane) {
                newLayout.inputs[index]->defaultValue[lane] =
                    node->inputs[index]->defaultValue[lane];
            }
            newLayout.inputs[index]->hasDefaultValue =
                node->inputs[index]->hasDefaultValue;
        }
        for (auto it = links.begin(); it != links.end();) {
            Link* link = it->get();
            if (!link || !link->toPin || link->toPin->owner != node) {
                ++it;
                continue;
            }
            std::size_t inputIndex = node->inputs.size();
            for (std::size_t index = 0; index < node->inputs.size(); ++index) {
                if (node->inputs[index].get() == link->toPin) {
                    inputIndex = index;
                    break;
                }
            }
            if (inputIndex < newLayout.inputs.size() &&
                newLayout.inputs[inputIndex] &&
                newLayout.inputs[inputIndex]->type == link->toPin->type) {
                link->toPin = newLayout.inputs[inputIndex].get();
                ++it;
            } else {
                it = links.erase(it);
            }
        }

        node->mode = mode;
        node->inputs = std::move(newLayout.inputs);
        for (const auto& input : node->inputs) {
            if (input) {
                input->owner = node;
            }
        }
        return true;
    }

    void NodeGraph::link(Pin* from, Pin* to) {
        if (!from || !to || from->isInput || !to->isInput ||
            from->type != to->type || !from->owner || !to->owner) {
            return;
        }

        const auto ownsPin = [this](const Pin* pin, bool input) {
            for (const auto& node : nodes) {
                if (!node || node.get() != pin->owner) {
                    continue;
                }
                const auto& pins = input ? node->inputs : node->outputs;
                for (const auto& candidate : pins) {
                    if (candidate.get() == pin) {
                        return true;
                    }
                }
                return false;
            }
            return false;
        };
        if (!ownsPin(from, false) || !ownsPin(to, true)) {
            return;
        }

        // Inputs have one source. The editor disconnects before rewiring; a
        // direct duplicate or second writer is rejected without changing it.
        for (const auto& link : links) {
            if (link && link->toPin == to) {
                return;
            }
        }

        auto nwLink = std::make_unique<Link>();
        nwLink->fromPin = from;
        nwLink->toPin = to;
        links.push_back(std::move(nwLink));
    }

    Pin* NodeGraph::getConnectedInput(Pin* toPin) const {
        for (const auto& l : links) {
            if (l->toPin == toPin) return l->fromPin;
        }
        return nullptr;
    }

    bool NodeGraph::unlink(Pin* from, Pin* to) {
        if (!from || !to) {
            return false;
        }
        for (auto it = links.begin(); it != links.end(); ++it) {
            if ((*it)->fromPin == from && (*it)->toPin == to) {
                links.erase(it);
                return true;
            }
        }
        return false;
    }

    void NodeGraph::disconnectInput(Pin* toPin) {
        if (!toPin) {
            return;
        }
        for (auto it = links.begin(); it != links.end();) {
            if ((*it)->toPin == toPin) {
                it = links.erase(it);
            } else {
                ++it;
            }
        }
    }

    bool NodeGraph::removeNode(ShaderNodeBase* node) {
        if (!node) {
            return false;
        }
        for (auto it = links.begin(); it != links.end();) {
            const Pin* from = (*it)->fromPin;
            const Pin* to = (*it)->toPin;
            const bool touches =
                (from && from->owner == node) || (to && to->owner == node);
            if (touches) {
                it = links.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = nodes.begin(); it != nodes.end(); ++it) {
            if (it->get() == node) {
                nodes.erase(it);
                return true;
            }
        }
        return false;
    }

    std::vector<ShaderNodeBase*> NodeGraph::getTopologicalOrder() const {
        // Simplified for prototype: just return nodes in added order (assuming user adds them correctly)
        // In real impl, we walk from OutputNode up the tree
        std::vector<ShaderNodeBase*> sorted;
        for (const auto& n : nodes) sorted.push_back(n.get());
        return sorted;
    }

    std::string NodeGraph::compileHLSL() const {
        ArtifactCore::ZeroString hlslCode = "// ShaderNode Auto-Generated HLSL\n\n";
        hlslCode += "float4 main_shader() {\n";
        
        auto sortedNodes = getTopologicalOrder();
        for (auto* node : sortedNodes) {
            // For inputs, resolve their variables before generating the node code
            for (auto& inPin : node->inputs) {
                Pin* source = getConnectedInput(inPin.get());
                ArtifactCore::ZeroString varName = shaderFmt("{}{}", node->id, inPin->name);
                ArtifactCore::ZeroString valCode = source ? shaderFmt("{}_out", source->owner->id) : inPin->getDefaultValueString();
                hlslCode += shaderFmt("    float4 {} = {};\n", std::string_view(varName), std::string_view(valCode));
            }
            // Generate node's own code
            ArtifactCore::ZeroString nodeCode = node->generateHLSL();
            // Indent lines without materializing a separate stream buffer.
            std::string_view nodeView = nodeCode;
            size_t start = 0;
            while (start < nodeView.size()) {
                const size_t end = nodeView.find('\n', start);
                const size_t lineEnd = (end == std::string_view::npos) ? nodeView.size() : end;
                hlslCode += "    ";
                hlslCode.append(nodeView.data() + start, lineEnd - start);
                hlslCode += "\n";
                if (end == std::string_view::npos) {
                    break;
                }
                start = end + 1;
            }
        }
        hlslCode += "}\n";
        return std::string(hlslCode.data(), hlslCode.length());
    }

    namespace {

    std::string matFloatLit(float v) {
        if (!std::isfinite(v)) {
            v = 0.0f;
        }
        std::string s = shaderFmt("{}", v);
        if (s.find('.') == std::string::npos &&
            s.find('e') == std::string::npos &&
            s.find('E') == std::string::npos) {
            s += ".0";
        }
        return s + "f";
    }

    std::string matFloat4Lit(float r, float g, float b, float a) {
        return shaderFmt("float4({},{},{},{})",
                           matFloatLit(r), matFloatLit(g),
                           matFloatLit(b), matFloatLit(a));
    }

    // Blender-style implicit conversion between value sockets.
    std::string matConvert(const std::string& v, PinType from, PinType to,
                           const std::string& fallback) {
        if (from == to) {
            return v;
        }
        if (to == PinType::Float) {
            if (from == PinType::Vector2 || from == PinType::Vector3 ||
                from == PinType::Vector4) {
                return v + ".x";
            }
            return fallback;
        }
        if (from == PinType::Float) {
            if (to == PinType::Vector2) {
                return shaderFmt("float2({0},{0})", v);
            }
            if (to == PinType::Vector3) {
                return shaderFmt("float3({0},{0},{0})", v);
            }
            if (to == PinType::Vector4) {
                return shaderFmt("float4({0},{0},{0},1.0f)", v);
            }
            return fallback;
        }
        if (from == PinType::Vector2 && to == PinType::Vector3) {
            return shaderFmt("float3({0}.xy,0.0f)", v);
        }
        if (from == PinType::Vector2 && to == PinType::Vector4) {
            return shaderFmt("float4({0}.xy,0.0f,1.0f)", v);
        }
        if (from == PinType::Vector3 && to == PinType::Vector2) {
            return v + ".xy";
        }
        if (from == PinType::Vector3 && to == PinType::Vector4) {
            return shaderFmt("float4({0}.xyz,1.0f)", v);
        }
        if (from == PinType::Vector4 && to == PinType::Vector2) {
            return v + ".xy";
        }
        if (from == PinType::Vector4 && to == PinType::Vector3) {
            return v + ".xyz";
        }
        return fallback;
    }

    using MaterialGraphInputSources =
        ArtifactCore::ArtifactHashMap<const Pin*, const Pin*>;

    struct MatResolver {
        const NodeGraph* graph = nullptr;
        const MaterialGraphInputSources* inputSources = nullptr;
        const Pin* inputPinFor(const ShaderNodeBase* node,
                               const std::string& inputName) const {
            for (const auto& input : node->inputs) {
                if (input && input->name == inputName) {
                    return input.get();
                }
            }
            return nullptr;
        }
        // (source node, source output pin) for a value input, or null.
        std::pair<const ShaderNodeBase*, const Pin*> sourceFor(
            const ShaderNodeBase* node, const std::string& inputName,
            PinType* outFromType = nullptr) const {
            for (const auto& inPin : node->inputs) {
                if (inPin->name != inputName) {
                    continue;
                }
                if (inputSources) {
                    const auto source = inputSources->find(inPin.get());
                    if (source != inputSources->end()) {
                        if (outFromType) {
                            *outFromType = source->second->type;
                        }
                        return {source->second->owner, source->second};
                    }
                    return {nullptr, nullptr};
                }
                // Fallback for callers that do not provide the compile-time
                // input index.
                for (const auto& link : graph->links) {
                    if (link && link->toPin == inPin.get() && link->fromPin) {
                        if (outFromType) {
                            *outFromType = link->fromPin->type;
                        }
                        return {link->fromPin->owner, link->fromPin};
                    }
                }
                return {nullptr, nullptr};
            }
            return {nullptr, nullptr};
        }
        std::string valueExpr(const ShaderNodeBase* node,
                              const std::string& pin, PinType toType,
                              const std::string& fallback) const {
            PinType fromType = toType;
            const auto src = sourceFor(node, pin, &fromType);
            if (!src.first || !src.second) {
                const Pin* input = inputPinFor(node, pin);
                if (input && input->hasDefaultValue && input->type == toType) {
                    return input->getDefaultValueString();
                }
                return fallback;
            }
            const std::string v = sanitizeShaderId(src.first->id) + "_" +
                                  src.second->name;
            return matConvert(v, fromType, toType, fallback);
        }
        // Bundle prefix for a Shader-typed input, or "" when unconnected
        // or linked from a non-Shader socket (Blender rejects those links;
        // here they fall back to defaults so output stays compilable).
        std::string bundlePrefix(const ShaderNodeBase* node,
                                 const std::string& pin) const {
            const auto src = sourceFor(node, pin);
            if (!src.first || !src.second) {
                return {};
            }
            if (src.second->type != PinType::Shader) {
                return {};
            }
            return sanitizeShaderId(src.first->id);
        }
    };

    void matEmitProceduralHelpers(std::string& out) {
        // Emitted once per block; node call sites reference these.
        // artMatGraph_ prefix avoids collisions with MeshRenderer symbols.
        out += "    float artMatGraph_hash21(float2 p)\n";
        out += "    {\n";
        out += "        float3 p3 = frac(float3(p.xyx) * 0.1031f);\n";
        out += "        p3 += dot(p3, p3.yzx + 33.33f);\n";
        out += "        return frac((p3.x + p3.y) * p3.z);\n";
        out += "    }\n";
        out += "    float artMatGraph_vnoise(float2 p)\n";
        out += "    {\n";
        out += "        float2 i = floor(p);\n";
        out += "        float2 f = frac(p);\n";
        out += "        float2 u = f * f * (3.0f - 2.0f * f);\n";
        out += "        float a = artMatGraph_hash21(i);\n";
        out += "        float b = artMatGraph_hash21(i + float2(1.0f, 0.0f));\n";
        out += "        float c = artMatGraph_hash21(i + float2(0.0f, 1.0f));\n";
        out += "        float d = artMatGraph_hash21(i + float2(1.0f, 1.0f));\n";
        out += "        return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);\n";
        out += "    }\n";
        out += "    float artMatGraph_fbm4(float2 p)\n";
        out += "    {\n";
        out += "        float v = 0.0f;\n";
        out += "        float amp = 0.5f;\n";
        out += "        for (int k = 0; k < 4; ++k)\n";
        out += "        {\n";
        out += "            v += amp * artMatGraph_vnoise(p);\n";
        out += "            p = p * 2.03f + float2(17.3f, 9.1f);\n";
        out += "            amp *= 0.5f;\n";
        out += "        }\n";
        out += "        return v;\n";
        out += "    }\n";
        out += "    void artMatGraph_voronoi(float2 p, out float dist, out float3 cell)\n";
        out += "    {\n";
        out += "        float2 ip = floor(p);\n";
        out += "        float2 fp = frac(p);\n";
        out += "        dist = 8.0f;\n";
        out += "        float2 best = float2(0.0f, 0.0f);\n";
        out += "        for (int j = -1; j <= 1; ++j)\n";
        out += "        {\n";
        out += "            for (int i = -1; i <= 1; ++i)\n";
        out += "            {\n";
        out += "                float2 g = float2(float(i), float(j));\n";
        out += "                float2 o = float2(artMatGraph_hash21(ip + g), artMatGraph_hash21(ip + g + 19.19f));\n";
        out += "                float2 r = g + o - fp;\n";
        out += "                float d = dot(r, r);\n";
        out += "                if (d < dist) { dist = d; best = ip + g; }\n";
        out += "            }\n";
        out += "        }\n";
        out += "        dist = sqrt(dist);\n";
        out += "        cell = float3(artMatGraph_hash21(best), artMatGraph_hash21(best + 7.7f), artMatGraph_hash21(best + 3.1f));\n";
        out += "    }\n";
        out += "    float3 artMatGraph_rgb2hsv(float3 c)\n";
        out += "    {\n";
        out += "        float4 K = float4(0.0f, -1.0f / 3.0f, 2.0f / 3.0f, -1.0f);\n";
        out += "        float4 p = lerp(float4(c.bg, K.wz), float4(c.gb, K.xy), step(c.b, c.g));\n";
        out += "        float4 q = lerp(float4(p.xyw, c.r), float4(c.r, p.yzx), step(p.x, c.r));\n";
        out += "        float d = q.x - min(q.w, q.y);\n";
        out += "        float e = 1e-10f;\n";
        out += "        return float3(abs(q.z + (q.w - q.y) / (6.0f * d + e)), d / (q.x + e), q.x);\n";
        out += "    }\n";
        out += "    float3 artMatGraph_rgb2hsl(float3 c)\n";
        out += "    {\n";
        out += "        float cMax = max(c.r, max(c.g, c.b));\n";
        out += "        float cMin = min(c.r, min(c.g, c.b));\n";
        out += "        float chroma = cMax - cMin;\n";
        out += "        float lightness = (cMax + cMin) * 0.5f;\n";
        out += "        float hue = 0.0f;\n";
        out += "        if (chroma > 1e-10f) {\n";
        out += "            if (cMax == c.r) { hue = (c.g - c.b) / chroma + (c.g < c.b ? 6.0f : 0.0f); }\n";
        out += "            else if (cMax == c.g) { hue = (c.b - c.r) / chroma + 2.0f; }\n";
        out += "            else { hue = (c.r - c.g) / chroma + 4.0f; }\n";
        out += "            hue /= 6.0f;\n";
        out += "        }\n";
        out += "        float saturation = chroma / max(1.0f - abs(2.0f * lightness - 1.0f), 1e-10f);\n";
        out += "        return float3(hue, saturation, lightness);\n";
        out += "    }\n";
        out += "    float3 artMatGraph_hsv2rgb(float3 c)\n";
        out += "    {\n";
        out += "        float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);\n";
        out += "        float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);\n";
        out += "        return c.z * lerp(K.xxx, saturate(p - K.xxx), c.y);\n";
        out += "    }\n";
        out += "    float3 artMatGraph_hsl2rgb(float3 c)\n";
        out += "    {\n";
        out += "        float hue = frac(c.x);\n";
        out += "        float saturation = saturate(c.y);\n";
        out += "        float lightness = saturate(c.z);\n";
        out += "        float3 p = saturate(abs(frac(hue + float3(0.0f, 2.0f / 3.0f, 1.0f / 3.0f)) * 6.0f - 3.0f) - 1.0f);\n";
        out += "        return lightness + saturation * (p - 0.5f) * (1.0f - abs(2.0f * lightness - 1.0f));\n";
        out += "    }\n";
    }

    } // namespace

    namespace {

    std::string matNodeTypeName(const ShaderNodeBase* n) {
        if (dynamic_cast<const ValueNode*>(n)) return "Value";
        if (dynamic_cast<const RGBNode*>(n)) return "RGB";
        if (dynamic_cast<const TexCoordNode*>(n)) return "TexCoord";
        if (dynamic_cast<const ImageTextureNode*>(n)) return "ImageTexture";
        if (dynamic_cast<const NoiseTextureNode*>(n)) return "Noise";
        if (dynamic_cast<const VoronoiTextureNode*>(n)) return "Voronoi";
        if (dynamic_cast<const CheckerTextureNode*>(n)) return "Checker";
        if (dynamic_cast<const GradientTextureNode*>(n)) return "Gradient";
        if (dynamic_cast<const MathNode*>(n)) return "Math";
        if (dynamic_cast<const MixRGBNode*>(n)) return "MixRGB";
        if (dynamic_cast<const ColorRampNode*>(n)) return "ColorRamp";
        if (dynamic_cast<const PrincipledBSDFNode*>(n)) return "Principled";
        if (dynamic_cast<const DiffuseBSDFNode*>(n)) return "DiffuseBSDF";
        if (dynamic_cast<const GlossyBSDFNode*>(n)) return "GlossyBSDF";
        if (dynamic_cast<const GlassBSDFNode*>(n)) return "GlassBSDF";
        if (dynamic_cast<const HoldoutNode*>(n)) return "Holdout";
        if (dynamic_cast<const EmissionNode*>(n)) return "Emission";
        if (dynamic_cast<const MixShaderNode*>(n)) return "MixShader";
        if (dynamic_cast<const GeometryNode*>(n)) return "Geometry";
        if (dynamic_cast<const FresnelNode*>(n)) return "Fresnel";
        if (dynamic_cast<const LayerWeightNode*>(n)) return "LayerWeight";
        if (dynamic_cast<const BlackbodyNode*>(n)) return "Blackbody";
        if (dynamic_cast<const NormalMapNode*>(n)) return "NormalMap";
        if (dynamic_cast<const BumpNode*>(n)) return "Bump";
        if (dynamic_cast<const InvertNode*>(n)) return "Invert";
        if (dynamic_cast<const GammaNode*>(n)) return "Gamma";
        if (dynamic_cast<const HueSatValNode*>(n)) return "HueSatVal";
        if (dynamic_cast<const LuminanceNode*>(n)) return "Luminance";
        if (dynamic_cast<const SeparateColorNode*>(n)) return "SeparateColor";
        if (dynamic_cast<const CombineColorNode*>(n)) return "CombineColor";
        if (dynamic_cast<const SeparateXYZNode*>(n)) return "SeparateXYZ";
        if (dynamic_cast<const CombineXYZNode*>(n)) return "CombineXYZ";
        if (dynamic_cast<const VectorMathNode*>(n)) return "VectorMath";
        if (dynamic_cast<const Vector3ScaleNode*>(n)) return "Vector3Scale";
        if (dynamic_cast<const Vector3DotNode*>(n)) return "Vector3Dot";
        if (dynamic_cast<const Vector3CrossNode*>(n)) return "Vector3Cross";
        if (dynamic_cast<const Vector3DistanceNode*>(n)) return "Vector3Distance";
        if (dynamic_cast<const Vector3LengthNode*>(n)) return "Vector3Length";
        if (dynamic_cast<const Vector3NormalizeNode*>(n)) return "Vector3Normalize";
        if (dynamic_cast<const Mapping3DNode*>(n)) return "Mapping3D";
        if (dynamic_cast<const MappingNode*>(n)) return "Mapping";
        if (dynamic_cast<const MapRangeNode*>(n)) return "MapRange";
        if (dynamic_cast<const ClampNode*>(n)) return "Clamp";
        if (dynamic_cast<const MaterialOutputNode*>(n)) return "MaterialOutput";
        if (dynamic_cast<const ColorNode*>(n)) return "LegacyColor";
        if (dynamic_cast<const AddNode*>(n)) return "LegacyAdd";
        if (dynamic_cast<const OutputNode*>(n)) return "LegacyOutput";
        return {};
    }

    MaterialGraphValueSemantic matValueSemanticForPin(
        const ShaderNodeBase* node, const Pin* pin) {
        if (!node || !pin) {
            return {};
        }
        if (pin->isInput) {
            const bool acceptsWorldNormal = pin->type == PinType::Vector3 &&
                pin->name == "Normal" &&
                (dynamic_cast<const FresnelNode*>(node) ||
                 dynamic_cast<const BumpNode*>(node) ||
                 dynamic_cast<const PrincipledBSDFNode*>(node) ||
                 dynamic_cast<const DiffuseBSDFNode*>(node) ||
                 dynamic_cast<const GlossyBSDFNode*>(node) ||
                 dynamic_cast<const GlassBSDFNode*>(node));
            if (acceptsWorldNormal) {
                return {MaterialGraphValueSemanticKind::Normal,
                        MaterialGraphCoordinateSpace::World,
                        MaterialGraphValueNormalization::NormalizeAtConsumer};
            }
            return {};
        }

        if (dynamic_cast<const TexCoordNode*>(node) &&
            pin->type == PinType::Vector2) {
            if (pin->name == "UV") {
                return {MaterialGraphValueSemanticKind::TextureCoordinate,
                        MaterialGraphCoordinateSpace::UV0,
                        MaterialGraphValueNormalization::None};
            }
            if (pin->name == "UV1") {
                return {MaterialGraphValueSemanticKind::TextureCoordinate,
                        MaterialGraphCoordinateSpace::UV1,
                        MaterialGraphValueNormalization::None};
            }
        }
        if (dynamic_cast<const GeometryNode*>(node) &&
            pin->type == PinType::Vector3) {
            if (pin->name == "Position") {
                return {MaterialGraphValueSemanticKind::Position,
                        MaterialGraphCoordinateSpace::World,
                        MaterialGraphValueNormalization::None};
            }
            if (pin->name == "Normal") {
                return {MaterialGraphValueSemanticKind::Normal,
                        MaterialGraphCoordinateSpace::World,
                        MaterialGraphValueNormalization::None};
            }
            if (pin->name == "Incoming") {
                return {MaterialGraphValueSemanticKind::Direction,
                        MaterialGraphCoordinateSpace::World,
                        MaterialGraphValueNormalization::None};
            }
        }
        if ((dynamic_cast<const NormalMapNode*>(node) ||
             dynamic_cast<const BumpNode*>(node)) &&
            pin->type == PinType::Vector3 && pin->name == "Normal") {
            return {MaterialGraphValueSemanticKind::Normal,
                    MaterialGraphCoordinateSpace::World,
                    MaterialGraphValueNormalization::None};
        }
        return {};
    }

    MaterialGraphSemanticInputPolicy matSemanticInputPolicyForPin(
        const ShaderNodeBase* node, const Pin* pin) {
        const MaterialGraphValueSemantic semantic =
            matValueSemanticForPin(node, pin);
        if (pin && pin->isInput &&
            semantic.kind == MaterialGraphValueSemanticKind::Normal) {
            return MaterialGraphSemanticInputPolicy::
                InterpretUnspecifiedInTargetSpace;
        }
        return MaterialGraphSemanticInputPolicy::Any;
    }

    bool matValueSemanticMatches(const MaterialGraphValueSemantic& left,
                                 const MaterialGraphValueSemantic& right) {
        return left.kind == right.kind &&
               left.coordinateSpace == right.coordinateSpace &&
               left.normalization == right.normalization;
    }

    bool matValueSemanticFitsType(const MaterialGraphValueSemantic& semantic,
                                  PinType type) {
        if (semantic.kind == MaterialGraphValueSemanticKind::Unspecified) {
            return semantic.coordinateSpace ==
                       MaterialGraphCoordinateSpace::Unspecified &&
                   semantic.normalization ==
                       MaterialGraphValueNormalization::None;
        }
        if (semantic.kind ==
            MaterialGraphValueSemanticKind::TextureCoordinate) {
            return type == PinType::Vector2 &&
                   (semantic.coordinateSpace ==
                        MaterialGraphCoordinateSpace::UV0 ||
                    semantic.coordinateSpace ==
                        MaterialGraphCoordinateSpace::UV1) &&
                   semantic.normalization ==
                       MaterialGraphValueNormalization::None;
        }
        if (type != PinType::Vector3 ||
            semantic.coordinateSpace ==
                MaterialGraphCoordinateSpace::Unspecified ||
            semantic.coordinateSpace == MaterialGraphCoordinateSpace::UV0 ||
            semantic.coordinateSpace == MaterialGraphCoordinateSpace::UV1) {
            return false;
        }
        if (semantic.normalization ==
                MaterialGraphValueNormalization::NormalizeAtConsumer &&
            semantic.kind != MaterialGraphValueSemanticKind::Normal &&
            semantic.kind != MaterialGraphValueSemanticKind::Direction) {
            return false;
        }
        return true;
    }

    bool matValueSemanticLinkCompatible(
        const MaterialGraphValueSemantic& source,
        const MaterialGraphValueSemantic& target,
        MaterialGraphSemanticInputPolicy policy) {
        if (target.kind == MaterialGraphValueSemanticKind::Unspecified) {
            return true;
        }
        if (source.kind == MaterialGraphValueSemanticKind::Unspecified) {
            return policy == MaterialGraphSemanticInputPolicy::
                InterpretUnspecifiedInTargetSpace;
        }
        return source.kind == target.kind &&
               source.coordinateSpace == target.coordinateSpace;
    }

    QString matValueSemanticKindName(MaterialGraphValueSemanticKind kind) {
        switch (kind) {
            case MaterialGraphValueSemanticKind::Unspecified:
                return QStringLiteral("unspecified");
            case MaterialGraphValueSemanticKind::Position:
                return QStringLiteral("position");
            case MaterialGraphValueSemanticKind::Direction:
                return QStringLiteral("direction");
            case MaterialGraphValueSemanticKind::Normal:
                return QStringLiteral("normal");
            case MaterialGraphValueSemanticKind::TextureCoordinate:
                return QStringLiteral("textureCoordinate");
        }
        return {};
    }

    QString matCoordinateSpaceName(MaterialGraphCoordinateSpace space) {
        switch (space) {
            case MaterialGraphCoordinateSpace::Unspecified:
                return QStringLiteral("unspecified");
            case MaterialGraphCoordinateSpace::Object:
                return QStringLiteral("object");
            case MaterialGraphCoordinateSpace::World:
                return QStringLiteral("world");
            case MaterialGraphCoordinateSpace::Tangent:
                return QStringLiteral("tangent");
            case MaterialGraphCoordinateSpace::UV0:
                return QStringLiteral("uv0");
            case MaterialGraphCoordinateSpace::UV1:
                return QStringLiteral("uv1");
        }
        return {};
    }

    QString matValueNormalizationName(MaterialGraphValueNormalization policy) {
        switch (policy) {
            case MaterialGraphValueNormalization::None:
                return QStringLiteral("none");
            case MaterialGraphValueNormalization::NormalizeAtConsumer:
                return QStringLiteral("normalizeAtConsumer");
        }
        return {};
    }

    QString matSemanticInputPolicyName(MaterialGraphSemanticInputPolicy policy) {
        switch (policy) {
            case MaterialGraphSemanticInputPolicy::Any:
                return QStringLiteral("any");
            case MaterialGraphSemanticInputPolicy::
                InterpretUnspecifiedInTargetSpace:
                return QStringLiteral("interpretUnspecifiedInTargetSpace");
        }
        return {};
    }

    QJsonObject matValueSemanticJson(
        const MaterialGraphValueSemantic& semantic) {
        QJsonObject object;
        object[QStringLiteral("kind")] =
            matValueSemanticKindName(semantic.kind);
        object[QStringLiteral("coordinateSpace")] =
            matCoordinateSpaceName(semantic.coordinateSpace);
        object[QStringLiteral("normalization")] =
            matValueNormalizationName(semantic.normalization);
        return object;
    }

    bool matParseValueSemantic(const QJsonValue& value,
                               MaterialGraphValueSemantic& semantic) {
        if (!value.isObject()) {
            return false;
        }
        const QJsonObject object = value.toObject();
        if (object.size() != 3) {
            return false;
        }
        const QString kind = object.value(QStringLiteral("kind")).toString();
        if (kind == QStringLiteral("unspecified"))
            semantic.kind = MaterialGraphValueSemanticKind::Unspecified;
        else if (kind == QStringLiteral("position"))
            semantic.kind = MaterialGraphValueSemanticKind::Position;
        else if (kind == QStringLiteral("direction"))
            semantic.kind = MaterialGraphValueSemanticKind::Direction;
        else if (kind == QStringLiteral("normal"))
            semantic.kind = MaterialGraphValueSemanticKind::Normal;
        else if (kind == QStringLiteral("textureCoordinate"))
            semantic.kind = MaterialGraphValueSemanticKind::TextureCoordinate;
        else
            return false;

        const QString space =
            object.value(QStringLiteral("coordinateSpace")).toString();
        if (space == QStringLiteral("unspecified"))
            semantic.coordinateSpace = MaterialGraphCoordinateSpace::Unspecified;
        else if (space == QStringLiteral("object"))
            semantic.coordinateSpace = MaterialGraphCoordinateSpace::Object;
        else if (space == QStringLiteral("world"))
            semantic.coordinateSpace = MaterialGraphCoordinateSpace::World;
        else if (space == QStringLiteral("tangent"))
            semantic.coordinateSpace = MaterialGraphCoordinateSpace::Tangent;
        else if (space == QStringLiteral("uv0"))
            semantic.coordinateSpace = MaterialGraphCoordinateSpace::UV0;
        else if (space == QStringLiteral("uv1"))
            semantic.coordinateSpace = MaterialGraphCoordinateSpace::UV1;
        else
            return false;

        const QString normalization =
            object.value(QStringLiteral("normalization")).toString();
        if (normalization == QStringLiteral("none"))
            semantic.normalization = MaterialGraphValueNormalization::None;
        else if (normalization == QStringLiteral("normalizeAtConsumer"))
            semantic.normalization =
                MaterialGraphValueNormalization::NormalizeAtConsumer;
        else
            return false;
        return true;
    }

    bool matParseSemanticInputPolicy(
        const QJsonValue& value,
        MaterialGraphSemanticInputPolicy& policy) {
        if (!value.isString()) {
            return false;
        }
        const QString name = value.toString();
        if (name == QStringLiteral("any")) {
            policy = MaterialGraphSemanticInputPolicy::Any;
        } else if (name == QStringLiteral("interpretUnspecifiedInTargetSpace")) {
            policy = MaterialGraphSemanticInputPolicy::
                InterpretUnspecifiedInTargetSpace;
        } else {
            return false;
        }
        return true;
    }

    std::unique_ptr<ShaderNodeBase> matCreateNode(const std::string& type,
                                                  const std::string& id,
                                                  const QJsonObject& params) {
        if (type == "Value") return std::make_unique<ValueNode>(id);
        if (type == "RGB") return std::make_unique<RGBNode>(id);
        if (type == "TexCoord") return std::make_unique<TexCoordNode>(id);
        if (type == "ImageTexture") return std::make_unique<ImageTextureNode>(id);
        if (type == "Noise") return std::make_unique<NoiseTextureNode>(id);
        if (type == "Voronoi") return std::make_unique<VoronoiTextureNode>(id);
        if (type == "Checker") return std::make_unique<CheckerTextureNode>(id);
        if (type == "Gradient") return std::make_unique<GradientTextureNode>(id);
        if (type == "Math") return std::make_unique<MathNode>(id);
        if (type == "MixRGB") return std::make_unique<MixRGBNode>(id);
        if (type == "ColorRamp") return std::make_unique<ColorRampNode>(id);
        if (type == "Principled") return std::make_unique<PrincipledBSDFNode>(id);
        if (type == "DiffuseBSDF") return std::make_unique<DiffuseBSDFNode>(id);
        if (type == "GlossyBSDF") return std::make_unique<GlossyBSDFNode>(id);
        if (type == "GlassBSDF") return std::make_unique<GlassBSDFNode>(id);
        if (type == "Holdout") return std::make_unique<HoldoutNode>(id);
        if (type == "Emission") return std::make_unique<EmissionNode>(id);
        if (type == "MixShader") return std::make_unique<MixShaderNode>(id);
        if (type == "Geometry") return std::make_unique<GeometryNode>(id);
        if (type == "Fresnel") return std::make_unique<FresnelNode>(id);
        if (type == "LayerWeight") return std::make_unique<LayerWeightNode>(id);
        if (type == "Blackbody") return std::make_unique<BlackbodyNode>(id);
        if (type == "NormalMap") return std::make_unique<NormalMapNode>(id);
        if (type == "Bump") return std::make_unique<BumpNode>(id);
        if (type == "Invert") return std::make_unique<InvertNode>(id);
        if (type == "Gamma") return std::make_unique<GammaNode>(id);
        if (type == "HueSatVal") return std::make_unique<HueSatValNode>(id);
        if (type == "Luminance") return std::make_unique<LuminanceNode>(id);
        if (type == "SeparateColor") {
            const QString mode = params.value(QStringLiteral("mode")).toString();
            const auto nodeMode = mode == QStringLiteral("HSV")
                ? SeparateColorNode::Mode::HSV
                : mode == QStringLiteral("HSL")
                    ? SeparateColorNode::Mode::HSL
                    : SeparateColorNode::Mode::RGB;
            return std::make_unique<SeparateColorNode>(id, nodeMode);
        }
        if (type == "CombineColor") {
            const QString mode = params.value(QStringLiteral("mode")).toString();
            const auto nodeMode = mode == QStringLiteral("HSV")
                ? CombineColorNode::Mode::HSV
                : mode == QStringLiteral("HSL")
                    ? CombineColorNode::Mode::HSL
                    : CombineColorNode::Mode::RGB;
            return std::make_unique<CombineColorNode>(id, nodeMode);
        }
        if (type == "SeparateXYZ") return std::make_unique<SeparateXYZNode>(id);
        if (type == "CombineXYZ") return std::make_unique<CombineXYZNode>(id);
        if (type == "VectorMath") {
            const int operation = params.value(QStringLiteral("operation"))
                                      .toInt(static_cast<int>(VectorMathNode::Op::Add));
            const int clampedOperation =
                operation >= static_cast<int>(VectorMathNode::Op::Add) &&
                        operation <= static_cast<int>(VectorMathNode::Op::Tangent)
                    ? operation
                    : static_cast<int>(VectorMathNode::Op::Add);
            return std::make_unique<VectorMathNode>(
                id, static_cast<VectorMathNode::Op>(clampedOperation));
        }
        if (type == "Vector3Scale") return std::make_unique<Vector3ScaleNode>(id);
        if (type == "Vector3Dot") return std::make_unique<Vector3DotNode>(id);
        if (type == "Vector3Cross") return std::make_unique<Vector3CrossNode>(id);
        if (type == "Vector3Distance") return std::make_unique<Vector3DistanceNode>(id);
        if (type == "Vector3Length") return std::make_unique<Vector3LengthNode>(id);
        if (type == "Vector3Normalize") return std::make_unique<Vector3NormalizeNode>(id);
        if (type == "Mapping3D") {
            const int mappingType = params.value(QStringLiteral("mappingType")).toInt(0);
            const int clampedType = mappingType >= 0 && mappingType <= 3
                ? mappingType : 0;
            return std::make_unique<Mapping3DNode>(
                id, static_cast<Mapping3DNode::Type>(clampedType));
        }
        if (type == "Mapping") return std::make_unique<MappingNode>(id);
        if (type == "MapRange") return std::make_unique<MapRangeNode>(id);
        if (type == "Clamp") return std::make_unique<ClampNode>(id);
        if (type == "MaterialOutput") return std::make_unique<MaterialOutputNode>(id);
        if (type == "LegacyColor") return std::make_unique<ColorNode>(id);
        if (type == "LegacyAdd") return std::make_unique<AddNode>(id);
        if (type == "LegacyOutput") return std::make_unique<OutputNode>(id);
        return nullptr;
    }

    double matFiniteDouble(const QJsonObject& o, const char* key, double fallback) {
        const double v = o.value(QLatin1String(key)).toDouble(fallback);
        return std::isfinite(v) ? v : fallback;
    }

    void matWriteParams(const ShaderNodeBase* n, QJsonObject& p) {
        if (const auto* v = dynamic_cast<const ValueNode*>(n)) {
            p[QStringLiteral("value")] = static_cast<double>(v->value);
        } else if (const auto* v = dynamic_cast<const RGBNode*>(n)) {
            p[QStringLiteral("r")] = static_cast<double>(v->r);
            p[QStringLiteral("g")] = static_cast<double>(v->g);
            p[QStringLiteral("b")] = static_cast<double>(v->b);
            p[QStringLiteral("a")] = static_cast<double>(v->a);
        } else if (const auto* v = dynamic_cast<const MathNode*>(n)) {
            p[QStringLiteral("op")] = static_cast<int>(v->op);
            p[QStringLiteral("clamp")] = v->clampResult;
        } else if (const auto* v = dynamic_cast<const VectorMathNode*>(n)) {
            p[QStringLiteral("operation")] = static_cast<int>(v->operation());
        } else if (const auto* v = dynamic_cast<const MixRGBNode*>(n)) {
            p[QStringLiteral("blend")] = static_cast<int>(v->blend);
            p[QStringLiteral("clampFactor")] = v->clampFactor;
            p[QStringLiteral("clampResult")] = v->clampResult;
        } else if (const auto* v = dynamic_cast<const ColorRampNode*>(n)) {
            p[QStringLiteral("interp")] = static_cast<int>(v->interp);
            QJsonArray stops;
            for (const auto& s : v->stops) {
                QJsonObject stop;
                stop[QStringLiteral("pos")] = static_cast<double>(s.pos);
                stop[QStringLiteral("r")] = static_cast<double>(s.r);
                stop[QStringLiteral("g")] = static_cast<double>(s.g);
                stop[QStringLiteral("b")] = static_cast<double>(s.b);
                stop[QStringLiteral("a")] = static_cast<double>(s.a);
                stops.push_back(stop);
            }
            p[QStringLiteral("stops")] = stops;
        } else if (const auto* v = dynamic_cast<const ImageTextureNode*>(n)) {
            p[QStringLiteral("slot")] = static_cast<int>(v->slot);
            p[QStringLiteral("assetId")] = QString::fromStdString(v->assetId);
            p[QStringLiteral("srgb")] = v->srgb;
        } else if (const auto* v = dynamic_cast<const GradientTextureNode*>(n)) {
            p[QStringLiteral("gradientType")] = static_cast<int>(v->gradientType);
        } else if (const auto* v = dynamic_cast<const Mapping3DNode*>(n)) {
            p[QStringLiteral("mappingType")] = static_cast<int>(v->mappingType);
            QJsonArray locationDefault;
            std::array<float, 3> savedLocation = v->locationDefault;
            for (const auto& input : v->inputs) {
                if (input && input->name == "Location" &&
                    input->type == PinType::Vector3 && input->hasDefaultValue) {
                    for (size_t lane = 0; lane < 3u; ++lane) {
                        savedLocation[lane] = input->defaultValue[lane];
                    }
                    break;
                }
            }
            for (const float component : savedLocation) {
                locationDefault.push_back(static_cast<double>(component));
            }
            p[QStringLiteral("locationDefault")] = locationDefault;
        } else if (dynamic_cast<const SeparateColorNode*>(n)) {
            const auto* colorNode = static_cast<const SeparateColorNode*>(n);
            const QString mode = colorNode->mode == SeparateColorNode::Mode::HSV
                ? QStringLiteral("HSV")
                : colorNode->mode == SeparateColorNode::Mode::HSL
                    ? QStringLiteral("HSL")
                    : QStringLiteral("RGB");
            p[QStringLiteral("mode")] = mode;
        } else if (const auto* colorNode =
                       dynamic_cast<const CombineColorNode*>(n)) {
            const QString mode = colorNode->mode == CombineColorNode::Mode::HSV
                ? QStringLiteral("HSV")
                : colorNode->mode == CombineColorNode::Mode::HSL
                    ? QStringLiteral("HSL")
                    : QStringLiteral("RGB");
            p[QStringLiteral("mode")] = mode;
        } else if (const auto* v = dynamic_cast<const MappingNode*>(n)) {
            p[QStringLiteral("scaleX")] = static_cast<double>(v->scaleX);
            p[QStringLiteral("scaleY")] = static_cast<double>(v->scaleY);
            p[QStringLiteral("rotationRadians")] = static_cast<double>(v->rotationRadians);
            p[QStringLiteral("offsetX")] = static_cast<double>(v->offsetX);
            p[QStringLiteral("offsetY")] = static_cast<double>(v->offsetY);
        } else if (const auto* v = dynamic_cast<const NormalMapNode*>(n)) {
            p[QStringLiteral("space")] = static_cast<int>(v->space);
            p[QStringLiteral("convention")] = static_cast<int>(v->convention);
        } else if (const auto* v = dynamic_cast<const MapRangeNode*>(n)) {
            p[QStringLiteral("interp")] = static_cast<int>(v->interp);
            p[QStringLiteral("clamp")] = v->clampRange;
        } else if (const auto* v = dynamic_cast<const MaterialOutputNode*>(n)) {
            p[QStringLiteral("active")] = v->active;
        } else if (const auto* v = dynamic_cast<const ColorNode*>(n)) {
            p[QStringLiteral("r")] = static_cast<double>(v->r);
            p[QStringLiteral("g")] = static_cast<double>(v->g);
            p[QStringLiteral("b")] = static_cast<double>(v->b);
            p[QStringLiteral("a")] = static_cast<double>(v->a);
        }
        QJsonObject socketDefaults;
        for (const auto& input : n->inputs) {
            if (!input || !input->hasDefaultValue || !input->isInput) {
                continue;
            }
            size_t laneCount = 0;
            switch (input->type) {
                case PinType::Float: laneCount = 1; break;
                case PinType::Vector2: laneCount = 2; break;
                case PinType::Vector3: laneCount = 3; break;
                case PinType::Vector4: laneCount = 4; break;
                default: continue;
            }
            QJsonArray values;
            for (size_t lane = 0; lane < laneCount; ++lane) {
                values.push_back(static_cast<double>(input->defaultValue[lane]));
            }
            socketDefaults[QString::fromStdString(input->name)] = values;
        }
        if (!socketDefaults.isEmpty()) {
            p[QStringLiteral("socketDefaults")] = socketDefaults;
        }
    }

    void matReadParams(ShaderNodeBase* n, const QJsonObject& p) {
        if (auto* v = dynamic_cast<ValueNode*>(n)) {
            v->value = static_cast<float>(matFiniteDouble(p, "value", v->value));
        } else if (auto* v = dynamic_cast<RGBNode*>(n)) {
            v->r = static_cast<float>(matFiniteDouble(p, "r", v->r));
            v->g = static_cast<float>(matFiniteDouble(p, "g", v->g));
            v->b = static_cast<float>(matFiniteDouble(p, "b", v->b));
            v->a = static_cast<float>(matFiniteDouble(p, "a", v->a));
        } else if (auto* v = dynamic_cast<MathNode*>(n)) {
            const int op = std::clamp(p.value(QStringLiteral("op")).toInt(0), 0, 16);
            v->op = static_cast<MathNode::Op>(op);
            v->clampResult = p.value(QStringLiteral("clamp")).toBool(v->clampResult);
        } else if (auto* v = dynamic_cast<MixRGBNode*>(n)) {
            const int blend = std::clamp(p.value(QStringLiteral("blend")).toInt(0), 0, 7);
            v->blend = static_cast<MixRGBNode::Blend>(blend);
            v->clampFactor = p.value(QStringLiteral("clampFactor")).toBool(v->clampFactor);
            v->clampResult = p.value(QStringLiteral("clampResult")).toBool(v->clampResult);
        } else if (auto* v = dynamic_cast<ColorRampNode*>(n)) {
            const int interp = std::clamp(p.value(QStringLiteral("interp")).toInt(0), 0, 2);
            v->interp = static_cast<ColorRampNode::Interp>(interp);
            const QJsonArray stops = p.value(QStringLiteral("stops")).toArray();
            if (!stops.isEmpty()) {
                v->stops.clear();
                for (const QJsonValue& entry : stops) {
                    const QJsonObject stop = entry.toObject();
                    ColorRampNode::Stop s;
                    s.pos = static_cast<float>(matFiniteDouble(stop, "pos", 0.0));
                    s.r = static_cast<float>(matFiniteDouble(stop, "r", 0.0));
                    s.g = static_cast<float>(matFiniteDouble(stop, "g", 0.0));
                    s.b = static_cast<float>(matFiniteDouble(stop, "b", 0.0));
                    s.a = static_cast<float>(matFiniteDouble(stop, "a", 1.0));
                    v->stops.push_back(s);
                    if (v->stops.size() >= 64) {
                        break;
                    }
                }
                if (v->stops.empty()) {
                    v->stops.push_back(ColorRampNode::Stop{0.0f, 0.0f, 0.0f, 0.0f, 1.0f});
                    v->stops.push_back(ColorRampNode::Stop{1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
                }
            }
        } else if (auto* v = dynamic_cast<ImageTextureNode*>(n)) {
            const int slot = std::clamp(p.value(QStringLiteral("slot")).toInt(0), 0, 5);
            v->slot = static_cast<ImageTextureNode::Slot>(slot);
            v->assetId = p.value(QStringLiteral("assetId")).toString().toStdString();
            v->srgb = p.value(QStringLiteral("srgb")).toBool(true);
        } else if (auto* v = dynamic_cast<GradientTextureNode*>(n)) {
            const int gradientType = std::clamp(
                p.value(QStringLiteral("gradientType")).toInt(0), 0, 6);
            v->gradientType = static_cast<GradientTextureNode::Type>(gradientType);
        } else if (auto* v = dynamic_cast<Mapping3DNode*>(n)) {
            const QJsonArray locationDefault =
                p.value(QStringLiteral("locationDefault")).toArray();
            if (locationDefault.size() == 3) {
                for (qsizetype lane = 0; lane < 3; ++lane) {
                    v->locationDefault[static_cast<size_t>(lane)] =
                        static_cast<float>(locationDefault.at(lane).toDouble());
                }
            }
            for (const auto& input : v->inputs) {
                if (!input || input->name != "Location" ||
                    input->type != PinType::Vector3) {
                    continue;
                }
                for (size_t lane = 0; lane < 3u; ++lane) {
                    input->defaultValue[lane] = v->locationDefault[lane];
                }
                input->hasDefaultValue = true;
                break;
            }
        } else if (auto* v = dynamic_cast<MappingNode*>(n)) {
            v->scaleX = static_cast<float>(matFiniteDouble(p, "scaleX", v->scaleX));
            v->scaleY = static_cast<float>(matFiniteDouble(p, "scaleY", v->scaleY));
            v->rotationRadians = static_cast<float>(
                matFiniteDouble(p, "rotationRadians", v->rotationRadians));
            v->offsetX = static_cast<float>(matFiniteDouble(p, "offsetX", v->offsetX));
            v->offsetY = static_cast<float>(matFiniteDouble(p, "offsetY", v->offsetY));
        } else if (auto* v = dynamic_cast<NormalMapNode*>(n)) {
            v->space = static_cast<NormalMapNode::Space>(
                std::clamp(p.value(QStringLiteral("space")).toInt(0), 0, 2));
            v->convention = static_cast<NormalMapNode::Convention>(
                std::clamp(p.value(QStringLiteral("convention")).toInt(0), 0, 1));
        } else if (auto* v = dynamic_cast<MapRangeNode*>(n)) {
            const int interp = std::clamp(p.value(QStringLiteral("interp")).toInt(0), 0, 3);
            v->interp = static_cast<MapRangeNode::Interp>(interp);
            v->clampRange = p.value(QStringLiteral("clamp")).toBool(v->clampRange);
        } else if (auto* v = dynamic_cast<MaterialOutputNode*>(n)) {
            v->active = p.value(QStringLiteral("active")).toBool(v->active);
        } else if (auto* v = dynamic_cast<ColorNode*>(n)) {
            v->r = static_cast<float>(matFiniteDouble(p, "r", v->r));
            v->g = static_cast<float>(matFiniteDouble(p, "g", v->g));
            v->b = static_cast<float>(matFiniteDouble(p, "b", v->b));
            v->a = static_cast<float>(matFiniteDouble(p, "a", v->a));
        }
    }

    Pin* matFindPin(const std::vector<std::unique_ptr<Pin>>& pins, const std::string& name) {
        for (const auto& pin : pins) {
            if (pin && pin->name == name) {
                return pin.get();
            }
        }
        return nullptr;
    }

    bool matReadSocketDefaults(ShaderNodeBase* node, const QJsonObject& params,
                               std::string& error) {
        const QJsonValue defaultsValue = params.value(QStringLiteral("socketDefaults"));
        if (defaultsValue.isUndefined()) {
            return true;
        }
        if (!defaultsValue.isObject()) {
            error = "socketDefaults must be an object";
            return false;
        }
        constexpr double maxFloat = static_cast<double>(std::numeric_limits<float>::max());
        const QJsonObject defaults = defaultsValue.toObject();
        for (auto it = defaults.constBegin(); it != defaults.constEnd(); ++it) {
            const std::string name = it.key().toStdString();
            Pin* input = matFindPin(node->inputs, name);
            if (!input || !input->isInput) {
                error = "unknown socket default: " + name;
                return false;
            }
            size_t laneCount = 0;
            switch (input->type) {
                case PinType::Float: laneCount = 1; break;
                case PinType::Vector2: laneCount = 2; break;
                case PinType::Vector3: laneCount = 3; break;
                case PinType::Vector4: laneCount = 4; break;
                default:
                    error = "socket default is not numeric: " + name;
                    return false;
            }
            const QJsonValue value = it.value();
            if (!value.isArray()) {
                error = "socket default must be an array: " + name;
                return false;
            }
            const QJsonArray values = value.toArray();
            if (values.size() != static_cast<qsizetype>(laneCount)) {
                error = "socket default has wrong arity: " + name;
                return false;
            }
            float parsed[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            for (size_t lane = 0; lane < laneCount; ++lane) {
                const QJsonValue component = values.at(static_cast<qsizetype>(lane));
                const double number = component.toDouble(
                    std::numeric_limits<double>::quiet_NaN());
                if (!component.isDouble() || !std::isfinite(number) ||
                    number < -maxFloat || number > maxFloat) {
                    error = "socket default contains an invalid number: " + name;
                    return false;
                }
                parsed[lane] = static_cast<float>(number);
            }
            for (size_t lane = 0; lane < 4; ++lane) {
                input->defaultValue[lane] = parsed[lane];
            }
            input->hasDefaultValue = true;
        }
        return true;
    }

    } // namespace

    std::string NodeGraph::toJson(const std::vector<MaterialGraphLayout>& layout) const {
        QJsonObject root;
        root[QStringLiteral("version")] = 3;
        root[QStringLiteral("kind")] = QStringLiteral("artifact-material-graph");
        QJsonArray nodeArray;
        ArtifactCore::NamedVector<const ShaderNodeBase*> orderedNodes{
            ArtifactCore::ContainerName{"ShaderGraphSerializationNodes"}};
        orderedNodes.reserve(nodes.size());
        for (const auto& node : nodes) {
            if (!node || matNodeTypeName(node.get()).empty()) {
                continue;
            }
            orderedNodes.push_back(node.get());
        }
        std::sort(orderedNodes.begin(), orderedNodes.end(),
                  [](const ShaderNodeBase* left, const ShaderNodeBase* right) {
                      return left->id < right->id;
                  });
        for (const ShaderNodeBase* node : orderedNodes) {
            const std::string type = matNodeTypeName(node);
            QJsonObject entry;
            entry[QStringLiteral("id")] = QString::fromStdString(node->id);
            entry[QStringLiteral("type")] = QString::fromStdString(type);
            for (const auto& placed : layout) {
                if (placed.nodeId == node->id) {
                    entry[QStringLiteral("x")] = static_cast<double>(placed.x);
                    entry[QStringLiteral("y")] = static_cast<double>(placed.y);
                    break;
                }
            }
            QJsonObject params;
            matWriteParams(node, params);
            entry[QStringLiteral("params")] = params;
            nodeArray.push_back(entry);
        }
        root[QStringLiteral("nodes")] = nodeArray;
        QJsonArray linkArray;
        ArtifactCore::NamedVector<const Link*> orderedLinks{
            ArtifactCore::ContainerName{"ShaderGraphSerializationLinks"}};
        orderedLinks.reserve(links.size());
        for (const auto& link : links) {
            if (!link || !link->fromPin || !link->toPin || !link->fromPin->owner ||
                !link->toPin->owner) {
                continue;
            }
            orderedLinks.push_back(link.get());
        }
        std::sort(orderedLinks.begin(), orderedLinks.end(),
                  [](const Link* left, const Link* right) {
                      const auto& leftFrom = left->fromPin->owner->id;
                      const auto& rightFrom = right->fromPin->owner->id;
                      if (leftFrom != rightFrom) {
                          return leftFrom < rightFrom;
                      }
                      if (left->fromPin->name != right->fromPin->name) {
                          return left->fromPin->name < right->fromPin->name;
                      }
                      const auto& leftTo = left->toPin->owner->id;
                      const auto& rightTo = right->toPin->owner->id;
                      if (leftTo != rightTo) {
                          return leftTo < rightTo;
                      }
                      return left->toPin->name < right->toPin->name;
                  });
        for (const Link* link : orderedLinks) {
            QJsonObject entry;
            entry[QStringLiteral("from")] = QString::fromStdString(link->fromPin->owner->id);
            entry[QStringLiteral("out")] = QString::fromStdString(link->fromPin->name);
            entry[QStringLiteral("to")] = QString::fromStdString(link->toPin->owner->id);
            entry[QStringLiteral("in")] = QString::fromStdString(link->toPin->name);
            linkArray.push_back(entry);
        }
        root[QStringLiteral("links")] = linkArray;
        const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
        return std::string(bytes.constData(), static_cast<size_t>(bytes.size()));
    }

    MaterialGraphLoadResult NodeGraph::fromJson(const std::string& json) {
        MaterialGraphLoadResult result;
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(
            QByteArray(json.data(), static_cast<qsizetype>(json.size())), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            result.error = std::string("JSON parse error: ") + parseError.errorString().toStdString();
            return result;
        }
        const QJsonObject root = document.object();
        const int version = root.value(QStringLiteral("version")).toInt(-1);
        if (version != 1 && version != 2 && version != 3) {
            result.error = "unsupported material graph version";
            return result;
        }
        const QJsonValue kindValue = root.value(QStringLiteral("kind"));
        if (kindValue.isString() &&
            kindValue.toString() != QStringLiteral("artifact-material-graph")) {
            result.error = "unsupported material graph kind";
            return result;
        }
        if (!root.contains(QStringLiteral("nodes")) ||
            !root.value(QStringLiteral("nodes")).isArray()) {
            result.error = "missing or invalid nodes array";
            return result;
        }
        NodeGraph staged;
        std::vector<std::pair<std::string, ShaderNodeBase*>> index;
        const QJsonArray nodeArray = root.value(QStringLiteral("nodes")).toArray();
        for (const QJsonValue& entryValue : nodeArray) {
            const QJsonObject entry = entryValue.toObject();
            const std::string id = entry.value(QStringLiteral("id")).toString().toStdString();
            const std::string type = entry.value(QStringLiteral("type")).toString().toStdString();
            if (id.empty()) {
                result.error = "node entry without id";
                return result;
            }
            bool duplicate = false;
            for (const auto& known : index) {
                if (known.first == id) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) {
                result.error = "duplicate node id: " + id;
                return result;
            }
            const QJsonObject params = entry.value(QStringLiteral("params")).toObject();
            auto created = matCreateNode(type, id, params);
            if (!created) {
                result.error = "unknown node type: " + type;
                return result;
            }
            constexpr double maxFloat =
                static_cast<double>(std::numeric_limits<float>::max());
            const auto validateFloatValue = [&](const QJsonValue& value,
                                                const std::string& field) {
                const double number = value.toDouble(
                    std::numeric_limits<double>::quiet_NaN());
                if (!value.isDouble() || !std::isfinite(number) ||
                    number < -maxFloat || number > maxFloat) {
                    result.error = "invalid float parameter: " + type + "." + field;
                    return false;
                }
                return true;
            };
            const auto validateFloatField = [&](const QJsonObject& object,
                                                const char* key) {
                const QJsonValue value = object.value(QLatin1String(key));
                return value.isUndefined() ||
                       validateFloatValue(value, std::string(key));
            };
            const auto validateEnum = [&](const char* key, int minimum,
                                          int maximum) {
                const QJsonValue value = params.value(QLatin1String(key));
                if (value.isUndefined()) {
                    return true;
                }
                const double number = value.toDouble(
                    std::numeric_limits<double>::quiet_NaN());
                if (!value.isDouble() || !std::isfinite(number) ||
                    std::floor(number) != number || number < minimum ||
                    number > maximum) {
                    result.error = "invalid enum parameter: " + type + "." + key;
                    return false;
                }
                return true;
            };
            if (type == "Value" && !validateFloatField(params, "value")) {
                return result;
            }
            if (type == "RGB" || type == "LegacyColor") {
                if (!validateFloatField(params, "r") ||
                    !validateFloatField(params, "g") ||
                    !validateFloatField(params, "b") ||
                    !validateFloatField(params, "a")) {
                    return result;
                }
                const QJsonValue alpha = params.value(QStringLiteral("a"));
                if (!alpha.isUndefined()) {
                    const double value = alpha.toDouble();
                    if (value < 0.0 || value > 1.0) {
                        result.error = "Base Color alpha must be within [0,1]";
                        return result;
                    }
                }
            }
            if (type == "Math" && !validateEnum("op", 0, 16)) {
                return result;
            }
            if (type == "VectorMath" && !validateEnum("operation", 0, 29)) {
                return result;
            }
            if (type == "MixRGB" && !validateEnum("blend", 0, 7)) {
                return result;
            }
            if (type == "ImageTexture" && !validateEnum("slot", 0, 5)) {
                return result;
            }
            if (type == "Gradient" && !validateEnum("gradientType", 0, 6)) {
                return result;
            }
            if (type == "Mapping3D" && !validateEnum("mappingType", 0, 3)) {
                return result;
            }
            if (type == "Mapping3D") {
                const QJsonValue locationValue =
                    params.value(QStringLiteral("locationDefault"));
                if (!locationValue.isUndefined()) {
                    if (!locationValue.isArray() ||
                        locationValue.toArray().size() != 3) {
                        result.error = "Mapping3D locationDefault must contain 3 numbers";
                        return result;
                    }
                    const QJsonArray components = locationValue.toArray();
                    for (qsizetype lane = 0; lane < 3; ++lane) {
                        if (!validateFloatValue(
                                components.at(lane),
                                "locationDefault[" + std::to_string(lane) + "]")) {
                            return result;
                        }
                    }
                }
            }
            if (type == "NormalMap" &&
                (!validateEnum("space", 0, 2) ||
                 !validateEnum("convention", 0, 1))) {
                return result;
            }
            if (type == "MapRange" && !validateEnum("interp", 0, 3)) {
                return result;
            }
            if (type == "ColorRamp") {
                if (!validateEnum("interp", 0, 2)) {
                    return result;
                }
                const QJsonValue stopsValue = params.value(QStringLiteral("stops"));
                if (!stopsValue.isUndefined()) {
                    if (!stopsValue.isArray()) {
                        result.error = "Color Ramp stops must be an array";
                        return result;
                    }
                    const QJsonArray stops = stopsValue.toArray();
                    if (stops.isEmpty() || stops.size() > 64) {
                        result.error = "Color Ramp stop count must be within [1,64]";
                        return result;
                    }
                    for (qsizetype stopIndex = 0; stopIndex < stops.size(); ++stopIndex) {
                        const QJsonValue stopValue = stops.at(stopIndex);
                        if (!stopValue.isObject()) {
                            result.error = "Color Ramp stop must be an object";
                            return result;
                        }
                        const QJsonObject stop = stopValue.toObject();
                        const char* keys[] = {"pos", "r", "g", "b", "a"};
                        for (const char* key : keys) {
                            const QJsonValue value = stop.value(QLatin1String(key));
                            if (!value.isUndefined() &&
                                !validateFloatValue(
                                    value, "stops[" + std::to_string(stopIndex) +
                                               "]." + key)) {
                                return result;
                            }
                        }
                        const QJsonValue alpha = stop.value(QStringLiteral("a"));
                        if (!alpha.isUndefined()) {
                            const double value = alpha.toDouble();
                            if (value < 0.0 || value > 1.0) {
                                result.error = "Color Ramp alpha must be within [0,1]";
                                return result;
                            }
                        }
                    }
                }
            }
            if (type == "SeparateColor") {
                const QJsonValue mode = params.value(QStringLiteral("mode"));
                if (!mode.isUndefined() &&
                    (!mode.isString() ||
                     (mode.toString() != QStringLiteral("RGB") &&
                      mode.toString() != QStringLiteral("HSV") &&
                      mode.toString() != QStringLiteral("HSL")))) {
                    result.error = "unsupported SeparateColor mode";
                    return result;
                }
            }
            if (type == "CombineColor") {
                const QJsonValue mode = params.value(QStringLiteral("mode"));
                if (!mode.isUndefined() &&
                    (!mode.isString() ||
                     (mode.toString() != QStringLiteral("RGB") &&
                      mode.toString() != QStringLiteral("HSV") &&
                      mode.toString() != QStringLiteral("HSL")))) {
                    result.error = "unsupported CombineColor mode";
                    return result;
                }
            }
            if (type == "Mapping") {
                const char* keys[] = {"scaleX", "scaleY", "rotationRadians",
                                      "offsetX", "offsetY"};
                for (const char* key : keys) {
                    const QJsonValue value = params.value(QLatin1String(key));
                    if (value.isUndefined()) {
                        continue;
                    }
                    const double number = value.toDouble(std::numeric_limits<double>::quiet_NaN());
                    if (!value.isDouble() || !std::isfinite(number) ||
                        number < -maxFloat || number > maxFloat) {
                        result.error = std::string("invalid Mapping parameter: ") + key;
                        return result;
                    }
                }
            }
            if (type == "ImageTexture") {
                const QJsonValue assetId = params.value(QStringLiteral("assetId"));
                const QJsonValue srgb = params.value(QStringLiteral("srgb"));
                if ((!assetId.isUndefined() &&
                     (!assetId.isString() || assetId.toString().size() > 64)) ||
                    (!srgb.isUndefined() && !srgb.isBool())) {
                    result.error = "invalid Image Texture asset parameters";
                    return result;
                }
            }
            if (type == "MaterialOutput") {
                const QJsonValue active = params.value(QStringLiteral("active"));
                if (!active.isUndefined() && !active.isBool()) {
                    result.error = "invalid Material Output active selection";
                    return result;
                }
            }
            matReadParams(created.get(), params);
            if (!matReadSocketDefaults(created.get(), params, result.error)) {
                return result;
            }
            double x = 0.0;
            double y = 0.0;
            bool hasPos = false;
            if (entry.contains(QStringLiteral("x")) && entry.contains(QStringLiteral("y"))) {
                x = entry.value(QStringLiteral("x")).toDouble(0.0);
                y = entry.value(QStringLiteral("y")).toDouble(0.0);
                hasPos = std::isfinite(x) && std::isfinite(y);
            }
            ShaderNodeBase* raw = staged.addNode(std::move(created));
            index.emplace_back(id, raw);
            if (hasPos) {
                result.layout.push_back(MaterialGraphLayout{
                    id, static_cast<float>(x), static_cast<float>(y)});
            }
        }
        int skippedLinks = 0;
        const QJsonArray linkArray = root.value(QStringLiteral("links")).toArray();
        for (const QJsonValue& entryValue : linkArray) {
            const QJsonObject entry = entryValue.toObject();
            const std::string fromId = entry.value(QStringLiteral("from")).toString().toStdString();
            const std::string outName = entry.value(QStringLiteral("out")).toString().toStdString();
            const std::string toId = entry.value(QStringLiteral("to")).toString().toStdString();
            const std::string inName = entry.value(QStringLiteral("in")).toString().toStdString();
            ShaderNodeBase* fromNode = nullptr;
            ShaderNodeBase* toNode = nullptr;
            for (const auto& known : index) {
                if (known.first == fromId) {
                    fromNode = known.second;
                }
                if (known.first == toId) {
                    toNode = known.second;
                }
            }
            Pin* fromPin = fromNode ? matFindPin(fromNode->outputs, outName) : nullptr;
            Pin* toPin = toNode ? matFindPin(toNode->inputs, inName) : nullptr;
            if (!fromPin || !toPin || fromPin->type != toPin->type) {
                ++skippedLinks;
                continue;
            }
            const size_t linkCountBefore = staged.links.size();
            staged.link(fromPin, toPin);
            if (staged.links.size() == linkCountBefore) {
                ++skippedLinks;
            }
        }
        if (skippedLinks > 0) {
            result.error = "skipped " + std::to_string(skippedLinks) + " link(s)";
            return result;
        }
        nodes = std::move(staged.nodes);
        links = std::move(staged.links);
        result.ok = true;
        return result;
    }

    MaterialGraphResult NodeGraph::compileMaterialGraph() const {
        MaterialGraphResult result;
        const auto fail = [&result](const std::string& msg) {
            result.ok = false;
            result.error = msg;
            result.requiresTransparentPass = false;
            result.closureCount = 1u;
            result.valueProgram = {};
            result.surfaceProgram = {};
            result.valueProgramJson.clear();
            result.surfaceProgramJson.clear();
            result.typedProgramJson.clear();
            result.typedProgramHashHex.clear();
            result.helperHlsl.clear();
            result.textureResourceCount = 0u;
            result.textureResources = {};
            result.blockHlsl =
                "    // Material graph invalid: " + msg + "\n"
                "    float4 graphBaseColor = float4(1.0f,0.0f,1.0f,1.0f);\n"
                "    float graphMetallic = 0.0f;\n"
                "    float graphRoughness = 0.5f;\n"
                "    float3 graphEmission = float3(0.0f,0.0f,0.0f);\n"
                "    float graphAlpha = 1.0f;\n"
                "    float3 graphNormalSample = normalSample;\n"
                "    float graphOcclusion = occlusionSample;\n"
                "    float graphPbrWeight = 1.0f;\n"
                "    float3 graphClosureEmission = float3(0.0f,0.0f,0.0f);\n"
                "    float3 graphWorldNormal = float3(0.0f,0.0f,1.0f);\n"
                "    float graphUseWorldNormal = 0.0f;\n";
            uint64_t h = 14695981039346656037ULL;
            for (unsigned char c : result.blockHlsl) {
                h ^= c;
                h *= 1099511628211ULL;
            }
            result.hashHex = shaderFmt("{:016x}", h);
            return result;
        };

        MaterialOutputNode* onlyOutput = nullptr;
        MaterialOutputNode* activeOutput = nullptr;
        size_t outputCount = 0u;
        size_t activeOutputCount = 0u;
        for (const auto& n : nodes) {
            if (auto* out = dynamic_cast<MaterialOutputNode*>(n.get())) {
                ++outputCount;
                onlyOutput = out;
                if (out->active) {
                    ++activeOutputCount;
                    activeOutput = out;
                }
            }
        }
        MaterialOutputNode* root = nullptr;
        if (outputCount == 1u) {
            root = onlyOutput;
        } else if (outputCount > 1u && activeOutputCount == 1u) {
            root = activeOutput;
        } else if (outputCount > 1u && activeOutputCount == 0u) {
            return fail("multiple Material Output nodes require explicit selection");
        } else if (outputCount > 1u) {
            return fail("multiple Material Output nodes have active selection");
        }
        if (!root) {
            return fail("no Material Output node");
        }

        // Index graph-owned nodes and input links once. Compilation is a cold
        // path, but walking every link for every node makes deep chains
        // quadratic and recursive traversal can exhaust the C++ call stack.
        ArtifactCore::ArtifactHashMap<const ShaderNodeBase*, std::uint8_t>
            visitState;
        visitState.reserve(nodes.size());
        for (const auto& node : nodes) {
            if (node) {
                visitState.tryEmplace(node.get(), std::uint8_t{0});
            }
        }

        MaterialGraphInputSources inputSources;
        inputSources.reserve(links.size());
        const auto ownsPin = [](const auto& pins, const Pin* candidate) {
            return std::any_of(pins.begin(), pins.end(),
                               [candidate](const auto& pin) {
                                 return pin && pin.get() == candidate;
                               });
        };
        for (const auto& link : links) {
            if (!link || !link->fromPin || !link->toPin ||
                !link->fromPin->owner || !link->toPin->owner) {
                return fail("invalid graph link endpoint");
            }
            const Pin* source = link->fromPin;
            const Pin* target = link->toPin;
            if (source->isInput || !target->isInput) {
                return fail("invalid graph link direction");
            }
            if (source->type != target->type) {
                return fail("incompatible graph link types");
            }
            if (!visitState.contains(source->owner) ||
                !visitState.contains(target->owner) ||
                !ownsPin(source->owner->outputs, source) ||
                !ownsPin(target->owner->inputs, target)) {
                return fail("graph link references a foreign pin");
            }
            if (!matValueSemanticLinkCompatible(
                    matValueSemanticForPin(source->owner, source),
                    matValueSemanticForPin(target->owner, target),
                    matSemanticInputPolicyForPin(target->owner, target))) {
                return fail("incompatible graph link semantic spaces");
            }
            if (!inputSources.tryEmplace(target, source).second) {
                return fail("multiple links target one input");
            }
        }

        // Iterative depth-first topological order from the active output.
        std::vector<ShaderNodeBase*> order;
        struct VisitFrame {
            ShaderNodeBase* node = nullptr;
            std::size_t nextInput = 0u;
        };
        const std::size_t reachableUpperBound =
            std::min(nodes.size(), inputSources.size() + 1u);
        order.reserve(reachableUpperBound);
        ArtifactCore::NamedVector<VisitFrame> traversal;
        traversal.reserve(reachableUpperBound);
        auto rootState = visitState.find(root);
        if (rootState == visitState.end()) {
            return fail("Material Output node is not owned by this graph");
        }
        rootState->second = 1u;
        traversal.push_back(VisitFrame{root, 0u});
        while (!traversal.isEmpty()) {
            VisitFrame* frame = traversal.back();
            if (!frame || !frame->node) {
                return fail("invalid graph traversal state");
            }
            if (frame->nextInput < frame->node->inputs.size()) {
                const Pin* input =
                    frame->node->inputs[frame->nextInput++].get();
                if (!input) {
                    return fail("null graph input pin");
                }
                const auto source = inputSources.find(input);
                if (source == inputSources.end()) {
                    continue;
                }
                ShaderNodeBase* dependency = source->second->owner;
                auto dependencyState = visitState.find(dependency);
                if (dependencyState == visitState.end()) {
                    return fail("graph link references a foreign node");
                }
                if (dependencyState->second == 1u) {
                    return fail("cycle detected");
                }
                if (dependencyState->second == 2u) {
                    continue;
                }
                dependencyState->second = 1u;
                traversal.push_back(VisitFrame{dependency, 0u});
                continue;
            }
            const auto nodeState = visitState.find(frame->node);
            if (nodeState == visitState.end()) {
                return fail("graph node is not owned by this graph");
            }
            nodeState->second = 2u;
            order.push_back(frame->node);
            traversal.popBack();
        }

        ArtifactCore::NamedVector<std::pair<std::string, const ShaderNodeBase*>>
            loweredIdentifiers{ArtifactCore::ContainerName{"ShaderGraphLoweredIdentifiers"}};
        loweredIdentifiers.reserve(order.size());
        for (const ShaderNodeBase* node : order) {
            loweredIdentifiers.push_back({sanitizeShaderId(node->id), node});
        }
        std::sort(loweredIdentifiers.begin(), loweredIdentifiers.end(),
                  [](const auto& left, const auto& right) {
                      if (left.first != right.first) {
                          return left.first < right.first;
                      }
                      return left.second->id < right.second->id;
                  });
        for (std::size_t index = 1; index < loweredIdentifiers.size(); ++index) {
            if (loweredIdentifiers[index - 1].first == loweredIdentifiers[index].first) {
                return fail("node identifiers collide after shader sanitization");
            }
        }

        MatResolver resolver{this, &inputSources};
        struct SurfaceClosure {
            const ShaderNodeBase* node = nullptr;
            std::string weightVariable;
        };
        std::vector<SurfaceClosure> surfaceClosures;
        std::string defaultWeightVariable = "artGraphWeight_Default";
        for (;;) {
            const bool collidesWithNode = std::any_of(
                order.begin(), order.end(), [&](const ShaderNodeBase* node) {
                    return (dynamic_cast<const PrincipledBSDFNode*>(node) ||
                            dynamic_cast<const DiffuseBSDFNode*>(node) ||
                            dynamic_cast<const GlossyBSDFNode*>(node) ||
                            dynamic_cast<const GlassBSDFNode*>(node) ||
                            dynamic_cast<const HoldoutNode*>(node) ||
                            dynamic_cast<const EmissionNode*>(node) ||
                            dynamic_cast<const MixShaderNode*>(node)) &&
                           ("artGraphWeight_" + sanitizeShaderId(node->id)) ==
                               defaultWeightVariable;
                });
            if (!collidesWithNode) {
                break;
            }
            defaultWeightVariable.push_back('_');
        }
        const auto isSupportedClosure = [](const ShaderNodeBase* node) {
            return !node ||
                   dynamic_cast<const PrincipledBSDFNode*>(node) ||
                   dynamic_cast<const DiffuseBSDFNode*>(node) ||
                   dynamic_cast<const GlossyBSDFNode*>(node) ||
                   dynamic_cast<const GlassBSDFNode*>(node) ||
                   dynamic_cast<const HoldoutNode*>(node) ||
                   dynamic_cast<const EmissionNode*>(node) ||
                   dynamic_cast<const MixShaderNode*>(node);
        };
        const auto rootSurface = resolver.sourceFor(root, "Surface");
        bool hasDefaultClosure = !rootSurface.first || !rootSurface.second;
        for (const ShaderNodeBase* node : order) {
            const auto* mix = dynamic_cast<const MixShaderNode*>(node);
            if (!mix) {
                continue;
            }
            for (const char* input : {"A", "B"}) {
                const auto branch = resolver.sourceFor(mix, input);
                if (!branch.first || !branch.second) {
                    hasDefaultClosure = true;
                } else if (!isSupportedClosure(branch.first)) {
                    return fail(std::string("unsupported shader closure in Mix Shader: ") +
                                branch.first->name);
                }
            }
        }
        if (rootSurface.first && rootSurface.second &&
            !isSupportedClosure(rootSurface.first)) {
            return fail(std::string("unsupported shader closure at Material Output: ") +
                        rootSurface.first->name);
        }
        if (!rootSurface.first || !rootSurface.second) {
            result.error = "warning: Surface unconnected, default Principled closure used";
        }
        // Preserve the selected surface graph as typed topology before the
        // compatibility HLSL splice flattens Mix Shader branches. Value
        // operands remain references into the serialized source graph.
        const auto isSurfaceProgramNode = [](const ShaderNodeBase* node) {
            return dynamic_cast<const PrincipledBSDFNode*>(node) ||
                   dynamic_cast<const DiffuseBSDFNode*>(node) ||
                   dynamic_cast<const GlossyBSDFNode*>(node) ||
                   dynamic_cast<const GlassBSDFNode*>(node) ||
                   dynamic_cast<const HoldoutNode*>(node) ||
                   dynamic_cast<const EmissionNode*>(node) ||
                   dynamic_cast<const MixShaderNode*>(node);
        };
        constexpr unsigned int kNoValueNode =
            std::numeric_limits<unsigned int>::max();
        ArtifactCore::ArtifactHashMap<const ShaderNodeBase*, unsigned int>
            valueNodeIndices;
        valueNodeIndices.reserve(order.size());
        result.valueProgram.nodes.reserve(order.size());
        for (const ShaderNodeBase* node : order) {
            if (!node || node == root || isSurfaceProgramNode(node)) {
                continue;
            }
            const std::string operation = matNodeTypeName(node);
            if (operation.empty()) {
                return fail("material graph value node has no stable operation identifier");
            }
            const auto* operationDescriptor =
                findCurrentMaterialGraphValueOperationDescriptor(operation);
            if (!operationDescriptor) {
                return fail("material graph value node has no registered operation contract");
            }
            if (result.valueProgram.nodes.size() >= kNoValueNode) {
                return fail("value program exceeds its node-index limit");
            }

            MaterialGraphValueNode valueNode;
            valueNode.nodeId = node->id;
            valueNode.operation = operation;
            valueNode.operationSemanticId = operationDescriptor->semanticId;
            valueNode.operationSchemaVersion = operationDescriptor->schemaVersion;
            valueNode.inputs.reserve(node->inputs.size());
            for (const auto& inputPin : node->inputs) {
                if (!inputPin) {
                    return fail("value program contains a null input socket");
                }
                if (inputPin->type == PinType::Shader) {
                    continue;
                }

                MaterialGraphValueInput valueInput;
                valueInput.socketId = inputPin->name;
                valueInput.valueType = inputPin->type;
                valueInput.operand.sourceType = inputPin->type;
                valueInput.semantic =
                    matValueSemanticForPin(node, inputPin.get());
                valueInput.semanticInputPolicy =
                    matSemanticInputPolicyForPin(node, inputPin.get());
                const auto source = inputSources.find(inputPin.get());
                if (source != inputSources.end() && source->second &&
                    source->second->owner) {
                    valueInput.operand.connected = true;
                    valueInput.operand.sourceNodeId =
                        source->second->owner->id;
                    valueInput.operand.sourceOutput = source->second->name;
                    valueInput.operand.sourceType = source->second->type;
                    const auto sourceIndex =
                        valueNodeIndices.find(source->second->owner);
                    if (sourceIndex == valueNodeIndices.end() ||
                        sourceIndex->second >=
                            result.valueProgram.nodes.size()) {
                        return fail("value input source is missing or out of topological order");
                    }
                    valueInput.operand.hasSourceNodeIndex = true;
                    valueInput.operand.sourceNodeIndex = sourceIndex->second;
                }
                if (inputPin->hasDefaultValue) {
                    valueInput.operand.usesNodeSemanticDefault = false;
                    valueInput.operand.hasDefaultValue = true;
                    for (std::size_t lane = 0; lane < 4u; ++lane) {
                        valueInput.operand.defaultValue[lane] =
                            inputPin->defaultValue[lane];
                    }
                }
                valueNode.inputs.append(std::move(valueInput));
            }

            valueNode.outputs.reserve(node->outputs.size());
            for (const auto& outputPin : node->outputs) {
                if (!outputPin) {
                    return fail("value program contains a null output socket");
                }
                if (outputPin->type == PinType::Shader) {
                    continue;
                }
                MaterialGraphValueOutput valueOutput;
                valueOutput.socketId = outputPin->name;
                valueOutput.valueType = outputPin->type;
                valueOutput.semantic =
                    matValueSemanticForPin(node, outputPin.get());
                valueNode.outputs.append(std::move(valueOutput));
            }

            const unsigned int valueNodeIndex = static_cast<unsigned int>(
                result.valueProgram.nodes.size());
            if (!valueNodeIndices.tryEmplace(node, valueNodeIndex).second) {
                return fail("value program contains a duplicate node reference");
            }
            result.valueProgram.nodes.append(std::move(valueNode));
        }

        const auto surfaceKindFor = [](const ShaderNodeBase* node) {
            if (dynamic_cast<const PrincipledBSDFNode*>(node)) {
                return MaterialGraphSurfaceNodeKind::Principled;
            }
            if (dynamic_cast<const DiffuseBSDFNode*>(node)) {
                return MaterialGraphSurfaceNodeKind::Diffuse;
            }
            if (dynamic_cast<const GlossyBSDFNode*>(node)) {
                return MaterialGraphSurfaceNodeKind::Glossy;
            }
            if (dynamic_cast<const GlassBSDFNode*>(node)) {
                return MaterialGraphSurfaceNodeKind::Glass;
            }
            if (dynamic_cast<const HoldoutNode*>(node)) {
                return MaterialGraphSurfaceNodeKind::Holdout;
            }
            if (dynamic_cast<const EmissionNode*>(node)) {
                return MaterialGraphSurfaceNodeKind::Emission;
            }
            return MaterialGraphSurfaceNodeKind::Mix;
        };
        const auto setSurfaceOperationIdentity = [](
            MaterialGraphSurfaceNode& surfaceNode) {
            const auto* descriptor =
                findCurrentMaterialGraphSurfaceOperationDescriptor(
                    surfaceNode.kind);
            if (!descriptor) {
                return false;
            }
            surfaceNode.operation = descriptor->operationId;
            surfaceNode.operationSemanticId = descriptor->semanticId;
            surfaceNode.operationSchemaVersion = descriptor->schemaVersion;
            return true;
        };
        const auto surfaceInputFor = [&inputSources, &valueNodeIndices](
                                         const ShaderNodeBase* owner,
                                         const Pin* pin) {
            MaterialGraphSurfaceInput surfaceInput;
            if (!owner || !pin) {
                return surfaceInput;
            }
            surfaceInput.socketId = pin->name;
            surfaceInput.valueType = pin->type;
            surfaceInput.operand.sourceType = pin->type;
            surfaceInput.semantic = matValueSemanticForPin(owner, pin);
            surfaceInput.semanticInputPolicy =
                matSemanticInputPolicyForPin(owner, pin);
            const auto source = inputSources.find(pin);
            if (source != inputSources.end() && source->second &&
                source->second->owner) {
                surfaceInput.operand.connected = true;
                surfaceInput.operand.sourceNodeId = source->second->owner->id;
                surfaceInput.operand.sourceOutput = source->second->name;
                surfaceInput.operand.sourceType = source->second->type;
                const auto valueSource =
                    valueNodeIndices.find(source->second->owner);
                if (valueSource != valueNodeIndices.end()) {
                    surfaceInput.operand.hasSourceNodeIndex = true;
                    surfaceInput.operand.sourceNodeIndex = valueSource->second;
                }
            }
            if (pin->hasDefaultValue) {
                surfaceInput.operand.usesNodeSemanticDefault = false;
                surfaceInput.operand.hasDefaultValue = true;
                for (std::size_t lane = 0; lane < 4u; ++lane) {
                    surfaceInput.operand.defaultValue[lane] =
                        pin->defaultValue[lane];
                }
            }
            return surfaceInput;
        };
        constexpr unsigned int kNoSurfaceNode =
            std::numeric_limits<unsigned int>::max();
        ArtifactCore::ArtifactHashMap<const ShaderNodeBase*, unsigned int>
            surfaceNodeIndices;
        surfaceNodeIndices.reserve(order.size());
        ArtifactCore::NamedVector<const ShaderNodeBase*> surfaceNodeOwners{
            ArtifactCore::ContainerName{"ShaderGraphSurfaceProgramNodes"}};
        surfaceNodeOwners.reserve(order.size() +
                                  (hasDefaultClosure ? 1u : 0u));
        result.surfaceProgram.nodes.reserve(order.size() +
                                            (hasDefaultClosure ? 1u : 0u));
        unsigned int defaultSurfaceIndex = kNoSurfaceNode;
        if (hasDefaultClosure) {
            defaultSurfaceIndex = 0u;
            MaterialGraphSurfaceNode defaultSurface;
            defaultSurface.kind =
                MaterialGraphSurfaceNodeKind::DefaultPrincipled;
            if (!setSurfaceOperationIdentity(defaultSurface)) {
                return fail("default surface has no registered operation contract");
            }
            result.surfaceProgram.nodes.append(std::move(defaultSurface));
            surfaceNodeOwners.push_back(nullptr);
        }
        for (const ShaderNodeBase* node : order) {
            if (!isSurfaceProgramNode(node)) {
                continue;
            }
            if (result.surfaceProgram.nodes.size() >= kNoSurfaceNode) {
                return fail("surface program exceeds its node-index limit");
            }

            MaterialGraphSurfaceNode surfaceNode;
            surfaceNode.nodeId = node->id;
            surfaceNode.kind = surfaceKindFor(node);
            if (!setSurfaceOperationIdentity(surfaceNode)) {
                return fail("surface node has no registered operation contract");
            }
            if (const auto* mix = dynamic_cast<const MixShaderNode*>(node)) {
                const Pin* factorPin = resolver.inputPinFor(mix, "Fac");
                if (!factorPin || factorPin->type != PinType::Float) {
                    return fail("Mix Shader factor is missing or not a Float");
                }
                surfaceNode.factor = surfaceInputFor(mix, factorPin);
                surfaceNode.hasFactor = true;

                const auto resolveBranchIndex = [&](const char* inputName) {
                    const auto branch = resolver.sourceFor(mix, inputName);
                    if (!branch.first || !branch.second) {
                        return defaultSurfaceIndex;
                    }
                    const auto index = surfaceNodeIndices.find(branch.first);
                    return index == surfaceNodeIndices.end()
                               ? kNoSurfaceNode : index->second;
                };
                surfaceNode.branchAIndex = resolveBranchIndex("A");
                surfaceNode.branchBIndex = resolveBranchIndex("B");
            } else {
                surfaceNode.valueInputs.reserve(node->inputs.size());
                for (const auto& inputPin : node->inputs) {
                    if (!inputPin || inputPin->type == PinType::Shader) {
                        continue;
                    }
                    surfaceNode.valueInputs.append(
                        surfaceInputFor(node, inputPin.get()));
                }
            }

            const unsigned int surfaceNodeIndex = static_cast<unsigned int>(
                result.surfaceProgram.nodes.size());
            if (!surfaceNodeIndices.tryEmplace(node, surfaceNodeIndex).second) {
                return fail("surface program contains a duplicate node reference");
            }
            result.surfaceProgram.nodes.append(std::move(surfaceNode));
            surfaceNodeOwners.push_back(node);
        }

        for (std::size_t index = 0;
             index < result.surfaceProgram.nodes.size(); ++index) {
            const MaterialGraphSurfaceNode& surfaceNode =
                result.surfaceProgram.nodes[index];
            if (surfaceNode.kind != MaterialGraphSurfaceNodeKind::Mix) {
                continue;
            }
            if (surfaceNode.branchAIndex == kNoSurfaceNode ||
                surfaceNode.branchBIndex == kNoSurfaceNode ||
                surfaceNode.branchAIndex >= result.surfaceProgram.nodes.size() ||
                surfaceNode.branchBIndex >= result.surfaceProgram.nodes.size() ||
                surfaceNode.branchAIndex >= index ||
                surfaceNode.branchBIndex >= index) {
                return fail("Mix Shader branch is missing or out of topological order");
            }
        }

        if (!rootSurface.first || !rootSurface.second) {
            result.surfaceProgram.output.surfaceNodeIndex = defaultSurfaceIndex;
        } else {
            const auto rootIndex = surfaceNodeIndices.find(rootSurface.first);
            if (rootIndex == surfaceNodeIndices.end()) {
                return fail("Material Output surface is missing from the surface program");
            }
            result.surfaceProgram.output.surfaceNodeIndex = rootIndex->second;
        }
        if (result.surfaceProgram.output.surfaceNodeIndex >=
            result.surfaceProgram.nodes.size()) {
            return fail("Material Output surface is missing from the surface program");
        }
        const Pin* displacementPin = resolver.inputPinFor(root, "Displacement");
        if (displacementPin) {
            const auto displacementSource = inputSources.find(displacementPin);
            if (displacementSource != inputSources.end()) {
                result.surfaceProgram.output.hasDisplacement = true;
                result.surfaceProgram.output.displacement =
                    surfaceInputFor(root, displacementPin);
            }
        }

        // The typed program now owns closure ordering and Mix topology. The
        // HLSL compatibility adapter consumes this list for its independent
        // leaf evaluator while later backends can consume the tree directly.
        for (std::size_t index = 0;
             index < result.surfaceProgram.nodes.size(); ++index) {
            const MaterialGraphSurfaceNode& surfaceNode =
                result.surfaceProgram.nodes[index];
            if (surfaceNode.kind ==
                MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                continue;
            } else if (surfaceNode.kind !=
                       MaterialGraphSurfaceNodeKind::Mix) {
                const ShaderNodeBase* sourceNode = surfaceNodeOwners[index];
                if (!sourceNode) {
                    return fail("surface closure lost its source graph node");
                }
                surfaceClosures.push_back({
                    sourceNode,
                    "artGraphWeight_" +
                        sanitizeShaderId(surfaceNode.nodeId)});
            }
        }
        if (hasDefaultClosure) {
            surfaceClosures.push_back({nullptr, defaultWeightVariable});
        }
        if (surfaceClosures.empty()) {
            return fail("Material Output Surface has no supported shader closure");
        }
        result.requiresTransparentPass = std::any_of(
            result.surfaceProgram.nodes.begin(),
            result.surfaceProgram.nodes.end(),
            [](const MaterialGraphSurfaceNode& node) {
                return node.kind == MaterialGraphSurfaceNodeKind::Holdout;
            });
        result.closureCount = static_cast<unsigned int>(surfaceClosures.size());

        const auto pinTypeName = [](PinType type) -> QString {
            switch (type) {
                case PinType::Float: return QStringLiteral("Float");
                case PinType::Vector2: return QStringLiteral("Vector2");
                case PinType::Vector3: return QStringLiteral("Vector3");
                case PinType::Vector4: return QStringLiteral("Vector4");
                case PinType::Texture2D: return QStringLiteral("Texture2D");
                case PinType::Shader: return QStringLiteral("Shader");
            }
            return QStringLiteral("Unknown");
        };
        const auto surfaceKindName = [](MaterialGraphSurfaceNodeKind kind)
            -> QString {
            switch (kind) {
                case MaterialGraphSurfaceNodeKind::DefaultPrincipled:
                    return QStringLiteral("defaultPrincipled");
                case MaterialGraphSurfaceNodeKind::Principled:
                    return QStringLiteral("principled");
                case MaterialGraphSurfaceNodeKind::Diffuse:
                    return QStringLiteral("diffuse");
                case MaterialGraphSurfaceNodeKind::Glossy:
                    return QStringLiteral("glossy");
                case MaterialGraphSurfaceNodeKind::Glass:
                    return QStringLiteral("glass");
                case MaterialGraphSurfaceNodeKind::Holdout:
                    return QStringLiteral("holdout");
                case MaterialGraphSurfaceNodeKind::Emission:
                    return QStringLiteral("emission");
                case MaterialGraphSurfaceNodeKind::Mix:
                    return QStringLiteral("mix");
            }
            return QStringLiteral("unknown");
        };
        const auto surfaceInputJson = [&](
                                            const MaterialGraphSurfaceInput& input) {
            QJsonObject inputObject;
            inputObject[QStringLiteral("socketId")] =
                QString::fromStdString(input.socketId);
            inputObject[QStringLiteral("valueType")] =
                pinTypeName(input.valueType);
            inputObject[QStringLiteral("semantic")] =
                matValueSemanticJson(input.semantic);
            inputObject[QStringLiteral("semanticPolicy")] =
                matSemanticInputPolicyName(input.semanticInputPolicy);
            QJsonObject operandObject;
            operandObject[QStringLiteral("sourceType")] =
                pinTypeName(input.operand.sourceType);
            operandObject[QStringLiteral("defaultPolicy")] =
                input.operand.usesNodeSemanticDefault
                    ? QStringLiteral("nodeSemantic")
                    : QStringLiteral("socketValue");
            if (input.operand.connected) {
                QJsonObject sourceObject;
                sourceObject[QStringLiteral("nodeId")] =
                    QString::fromStdString(input.operand.sourceNodeId);
                sourceObject[QStringLiteral("socketId")] =
                    QString::fromStdString(input.operand.sourceOutput);
                if (input.operand.hasSourceNodeIndex) {
                    sourceObject[QStringLiteral("valueNodeIndex")] =
                        static_cast<double>(input.operand.sourceNodeIndex);
                }
                operandObject[QStringLiteral("source")] = sourceObject;
            } else {
                operandObject[QStringLiteral("source")] =
                    QJsonValue(QJsonValue::Null);
            }
            if (input.operand.hasDefaultValue) {
                QJsonArray defaults;
                for (const float value : input.operand.defaultValue) {
                    defaults.append(static_cast<double>(value));
                }
                operandObject[QStringLiteral("defaultValue")] = defaults;
            }
            inputObject[QStringLiteral("operand")] = operandObject;
            return inputObject;
        };
        const auto valueInputJson = [&](const MaterialGraphValueInput& input) {
            MaterialGraphSurfaceInput serializableInput;
            serializableInput.socketId = input.socketId;
            serializableInput.valueType = input.valueType;
            serializableInput.operand = input.operand;
            serializableInput.semantic = input.semantic;
            serializableInput.semanticInputPolicy =
                input.semanticInputPolicy;
            return surfaceInputJson(serializableInput);
        };
        const auto valueParameterKindName = [](
                                                MaterialGraphValueParameterKind kind) {
            switch (kind) {
                case MaterialGraphValueParameterKind::Null:
                    return QStringLiteral("null");
                case MaterialGraphValueParameterKind::Boolean:
                    return QStringLiteral("boolean");
                case MaterialGraphValueParameterKind::Number:
                    return QStringLiteral("number");
                case MaterialGraphValueParameterKind::String:
                    return QStringLiteral("string");
                case MaterialGraphValueParameterKind::Object:
                    return QStringLiteral("object");
                case MaterialGraphValueParameterKind::Array:
                    return QStringLiteral("array");
            }
            return QStringLiteral("null");
        };
        const auto valueParametersJson = [&](const auto& parameters) {
            QJsonArray parameterArray;
            for (const auto& parameter : parameters) {
                QJsonObject parameterObject;
                parameterObject[QStringLiteral("path")] =
                    QString::fromStdString(parameter.path);
                parameterObject[QStringLiteral("kind")] =
                    valueParameterKindName(parameter.kind);
                switch (parameter.kind) {
                    case MaterialGraphValueParameterKind::Boolean:
                        parameterObject[QStringLiteral("value")] =
                            parameter.booleanValue;
                        break;
                    case MaterialGraphValueParameterKind::Number:
                        parameterObject[QStringLiteral("value")] =
                            parameter.numberValue;
                        break;
                    case MaterialGraphValueParameterKind::String:
                        parameterObject[QStringLiteral("value")] =
                            QString::fromStdString(parameter.stringValue);
                        break;
                    case MaterialGraphValueParameterKind::Null:
                    case MaterialGraphValueParameterKind::Object:
                    case MaterialGraphValueParameterKind::Array:
                        break;
                }
                parameterArray.append(parameterObject);
            }
            return parameterArray;
        };
        const auto surfaceReferenceJson = [&](unsigned int nodeIndex) {
            QJsonObject referenceObject;
            referenceObject[QStringLiteral("nodeIndex")] =
                static_cast<double>(nodeIndex);
            const MaterialGraphSurfaceNode& node =
                result.surfaceProgram.nodes[nodeIndex];
            if (node.kind == MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                referenceObject[QStringLiteral("nodeId")] =
                    QJsonValue(QJsonValue::Null);
            } else {
                referenceObject[QStringLiteral("nodeId")] =
                    QString::fromStdString(node.nodeId);
            }
            return referenceObject;
        };

        QJsonObject surfaceProgramObject;
        surfaceProgramObject[QStringLiteral("schemaId")] =
            QStringLiteral("artifact.material-surface-program");
        surfaceProgramObject[QStringLiteral("schemaVersion")] =
            static_cast<int>(result.surfaceProgram.schemaVersion);
        const std::string sourceGraphJson =
            toJson(std::vector<MaterialGraphLayout>{});
        const QByteArray sourceGraphBytes(
            sourceGraphJson.data(), static_cast<qsizetype>(sourceGraphJson.size()));
        QJsonParseError sourceGraphParseError{};
        const QJsonDocument sourceGraphDocument = QJsonDocument::fromJson(
            sourceGraphBytes, &sourceGraphParseError);
        if (sourceGraphParseError.error != QJsonParseError::NoError ||
            !sourceGraphDocument.isObject()) {
            return fail("source graph could not be serialized for the surface program");
        }
        surfaceProgramObject[QStringLiteral("sourceGraph")] =
            sourceGraphDocument.object();

        const QJsonArray sourceGraphNodes =
            sourceGraphDocument.object().value(QStringLiteral("nodes")).toArray();
        ArtifactCore::ArtifactHashMap<std::string, std::size_t>
            sourceGraphNodeIndices;
        sourceGraphNodeIndices.reserve(
            static_cast<std::size_t>(sourceGraphNodes.size()));
        for (qsizetype index = 0; index < sourceGraphNodes.size(); ++index) {
            const QJsonObject sourceNode =
                sourceGraphNodes.at(index).toObject();
            const std::string nodeId =
                sourceNode.value(QStringLiteral("id")).toString().toStdString();
            if (nodeId.empty() ||
                !sourceGraphNodeIndices.tryEmplace(
                    nodeId, static_cast<std::size_t>(index)).second) {
                return fail("source graph has a missing or duplicate node identifier");
            }
        }

        const auto escapeJsonPointerSegment = [](QString segment) {
            segment.replace(QLatin1Char('~'), QStringLiteral("~0"));
            segment.replace(QLatin1Char('/'), QStringLiteral("~1"));
            return segment;
        };
        const auto appendParameterValue = [&](auto&& self,
                                              auto& destination,
                                              const QJsonValue& value,
                                              const QString& path) -> void {
            MaterialGraphValueParameter parameter;
            parameter.path = path.toStdString();
            if (value.isUndefined() || value.isNull()) {
                parameter.kind = MaterialGraphValueParameterKind::Null;
                destination.append(std::move(parameter));
                return;
            }
            if (value.isBool()) {
                parameter.kind = MaterialGraphValueParameterKind::Boolean;
                parameter.booleanValue = value.toBool();
                destination.append(std::move(parameter));
                return;
            }
            if (value.isDouble()) {
                parameter.kind = MaterialGraphValueParameterKind::Number;
                parameter.numberValue = value.toDouble();
                destination.append(std::move(parameter));
                return;
            }
            if (value.isString()) {
                parameter.kind = MaterialGraphValueParameterKind::String;
                parameter.stringValue = value.toString().toStdString();
                destination.append(std::move(parameter));
                return;
            }
            if (value.isObject()) {
                parameter.kind = MaterialGraphValueParameterKind::Object;
                destination.append(std::move(parameter));
                const QJsonObject object = value.toObject();
                for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
                    const QString childPath =
                        path + QLatin1Char('/') +
                        escapeJsonPointerSegment(it.key());
                    self(self, destination, it.value(), childPath);
                }
                return;
            }
            if (value.isArray()) {
                parameter.kind = MaterialGraphValueParameterKind::Array;
                destination.append(std::move(parameter));
                const QJsonArray array = value.toArray();
                for (qsizetype index = 0; index < array.size(); ++index) {
                    const QString childPath =
                        path + QLatin1Char('/') + QString::number(index);
                    self(self, destination, array.at(index), childPath);
                }
                return;
            }
            parameter.kind = MaterialGraphValueParameterKind::Null;
            destination.append(std::move(parameter));
        };
        const auto populateParameters = [&](const std::string& nodeId,
                                            auto& destination) {
            const auto sourceIndex = sourceGraphNodeIndices.find(nodeId);
            if (sourceIndex == sourceGraphNodeIndices.end() ||
                sourceIndex->second >=
                    static_cast<std::size_t>(sourceGraphNodes.size())) {
                return false;
            }
            const QJsonObject sourceNode = sourceGraphNodes.at(
                static_cast<qsizetype>(sourceIndex->second)).toObject();
            const QJsonValue parameterValue =
                sourceNode.value(QStringLiteral("params"));
            if (!parameterValue.isObject()) {
                return false;
            }
            const QJsonObject parameters = parameterValue.toObject();
            for (auto it = parameters.constBegin(); it != parameters.constEnd(); ++it) {
                const QString path = QLatin1Char('/') +
                    escapeJsonPointerSegment(it.key());
                appendParameterValue(appendParameterValue, destination,
                                     it.value(), path);
            }
            return true;
        };
        for (auto& node : result.valueProgram.nodes) {
            if (!populateParameters(node.nodeId, node.parameters)) {
                return fail("value program node parameters are missing from the source graph");
            }
        }
        for (auto& node : result.surfaceProgram.nodes) {
            if (node.kind == MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                continue;
            }
            if (!populateParameters(node.nodeId, node.parameters)) {
                return fail("surface program node parameters are missing from the source graph");
            }
        }

        QJsonObject valueProgramObject;
        valueProgramObject[QStringLiteral("schemaId")] =
            QStringLiteral("artifact.material-value-program");
        valueProgramObject[QStringLiteral("schemaVersion")] =
            static_cast<int>(result.valueProgram.schemaVersion);
        QJsonArray valueNodeArray;
        for (const auto& node : result.valueProgram.nodes) {
            QJsonObject nodeObject;
            nodeObject[QStringLiteral("nodeId")] =
                QString::fromStdString(node.nodeId);
            nodeObject[QStringLiteral("operation")] =
                QString::fromStdString(node.operation);
            nodeObject[QStringLiteral("operationSemanticId")] =
                QString::fromStdString(node.operationSemanticId);
            nodeObject[QStringLiteral("operationSchemaVersion")] =
                static_cast<int>(node.operationSchemaVersion);
            QJsonArray inputArray;
            for (const auto& input : node.inputs) {
                inputArray.append(valueInputJson(input));
            }
            nodeObject[QStringLiteral("inputs")] = inputArray;
            QJsonArray outputArray;
            for (const auto& output : node.outputs) {
                QJsonObject outputObject;
                outputObject[QStringLiteral("socketId")] =
                    QString::fromStdString(output.socketId);
                outputObject[QStringLiteral("valueType")] =
                    pinTypeName(output.valueType);
                outputObject[QStringLiteral("semantic")] =
                    matValueSemanticJson(output.semantic);
                outputArray.append(outputObject);
            }
            nodeObject[QStringLiteral("outputs")] = outputArray;
            nodeObject[QStringLiteral("parameters")] =
                valueParametersJson(node.parameters);
            valueNodeArray.append(nodeObject);
        }
        valueProgramObject[QStringLiteral("nodes")] = valueNodeArray;
        surfaceProgramObject[QStringLiteral("valueProgram")] =
            valueProgramObject;
        const QByteArray valueProgramBytes =
            QJsonDocument(valueProgramObject).toJson(QJsonDocument::Compact);
        result.valueProgramJson = std::string(
            valueProgramBytes.constData(),
            static_cast<std::size_t>(valueProgramBytes.size()));

        QJsonArray surfaceNodeArray;
        for (const auto& node : result.surfaceProgram.nodes) {
            QJsonObject nodeObject;
            if (node.kind == MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                nodeObject[QStringLiteral("nodeId")] =
                    QJsonValue(QJsonValue::Null);
            } else {
                nodeObject[QStringLiteral("nodeId")] =
                    QString::fromStdString(node.nodeId);
            }
            nodeObject[QStringLiteral("kind")] = surfaceKindName(node.kind);
            nodeObject[QStringLiteral("operation")] =
                QString::fromStdString(node.operation);
            nodeObject[QStringLiteral("operationSemanticId")] =
                QString::fromStdString(node.operationSemanticId);
            nodeObject[QStringLiteral("operationSchemaVersion")] =
                static_cast<int>(node.operationSchemaVersion);
            nodeObject[QStringLiteral("parameters")] =
                valueParametersJson(node.parameters);
            QJsonArray inputArray;
            for (const auto& input : node.valueInputs) {
                inputArray.append(surfaceInputJson(input));
            }
            nodeObject[QStringLiteral("inputs")] = inputArray;
            if (node.kind == MaterialGraphSurfaceNodeKind::Mix) {
                nodeObject[QStringLiteral("factor")] =
                    surfaceInputJson(node.factor);
                nodeObject[QStringLiteral("factorPolicy")] =
                    QStringLiteral("saturate01");
                nodeObject[QStringLiteral("aWeightPolicy")] =
                    QStringLiteral("oneMinusFactor");
                nodeObject[QStringLiteral("bWeightPolicy")] =
                    QStringLiteral("factor");
                nodeObject[QStringLiteral("a")] =
                    surfaceReferenceJson(node.branchAIndex);
                nodeObject[QStringLiteral("b")] =
                    surfaceReferenceJson(node.branchBIndex);
            } else if (node.kind == MaterialGraphSurfaceNodeKind::Holdout) {
                nodeObject[QStringLiteral("coveragePolicy")] =
                    QStringLiteral("zero");
            }
            surfaceNodeArray.append(nodeObject);
        }
        surfaceProgramObject[QStringLiteral("nodes")] = surfaceNodeArray;

        QJsonObject surfaceOutputObject;
        surfaceOutputObject[QStringLiteral("surface")] = surfaceReferenceJson(
            result.surfaceProgram.output.surfaceNodeIndex);
        if (result.surfaceProgram.output.hasDisplacement) {
            surfaceOutputObject[QStringLiteral("displacement")] =
                surfaceInputJson(result.surfaceProgram.output.displacement);
        } else {
            surfaceOutputObject[QStringLiteral("displacement")] =
                QJsonValue(QJsonValue::Null);
        }
        surfaceOutputObject[QStringLiteral("volume")] =
            QJsonValue(QJsonValue::Null);
        surfaceProgramObject[QStringLiteral("output")] = surfaceOutputObject;
        const QByteArray surfaceProgramBytes =
            QJsonDocument(surfaceProgramObject).toJson(QJsonDocument::Compact);
        result.surfaceProgramJson = std::string(
            surfaceProgramBytes.constData(),
            static_cast<std::size_t>(surfaceProgramBytes.size()));

        QJsonObject typedSurfaceObject = surfaceProgramObject;
        typedSurfaceObject.remove(QStringLiteral("sourceGraph"));
        typedSurfaceObject.remove(QStringLiteral("valueProgram"));
        QJsonObject typedProgramObject;
        typedProgramObject[QStringLiteral("schemaId")] =
            QStringLiteral("artifact.material-program");
        typedProgramObject[QStringLiteral("schemaVersion")] =
            static_cast<int>(MaterialGraphProgramSchemaVersion);
        typedProgramObject[QStringLiteral("valueProgram")] =
            valueProgramObject;
        typedProgramObject[QStringLiteral("surfaceProgram")] =
            typedSurfaceObject;
        const QByteArray typedProgramBytes =
            QJsonDocument(typedProgramObject).toJson(QJsonDocument::Compact);
        result.typedProgramJson = std::string(
            typedProgramBytes.constData(),
            static_cast<std::size_t>(typedProgramBytes.size()));
        std::uint64_t typedProgramHash = 14695981039346656037ULL;
        for (const unsigned char byte : result.typedProgramJson) {
            typedProgramHash ^= byte;
            typedProgramHash *= 1099511628211ULL;
        }
        result.typedProgramHashHex =
            shaderFmt("{:016x}", typedProgramHash);

        std::string block = "    // Material graph auto-generated block\n";
        // World-normal override channel. Declared up front so any node can
        // set it; the renderer epilogue applies it.
        block += "    float3 graphWorldNormal = float3(0.0f,0.0f,1.0f);\n";
        block += "    float graphUseWorldNormal = 0.0f;\n";
        for (const auto& surfaceNode : result.surfaceProgram.nodes) {
            if (surfaceNode.kind !=
                MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                block += shaderFmt("    float artGraphWeight_{0} = 0.0f;\n",
                                     sanitizeShaderId(surfaceNode.nodeId));
            }
        }
        if (hasDefaultClosure) {
            block += shaderFmt("    float {0} = 0.0f;\n",
                                 defaultWeightVariable);
        }
        const auto typedValueNodeFor =
            [&result, &valueNodeIndices](const ShaderNodeBase* graphNode)
                -> const MaterialGraphValueNode* {
            const auto index = valueNodeIndices.find(graphNode);
            if (index == valueNodeIndices.end() ||
                index->second >= result.valueProgram.nodes.size()) {
                return nullptr;
            }
            return &result.valueProgram.nodes[index->second];
        };
        const auto typedValueInputExpr = [&result](
            const MaterialGraphValueNode& valueNode,
            const std::string& socketId, PinType targetType,
            const std::string& fallback) -> std::pair<bool, std::string> {
            const auto input = std::find_if(
                valueNode.inputs.begin(), valueNode.inputs.end(),
                [&socketId](const MaterialGraphValueInput& candidate) {
                    return candidate.socketId == socketId;
                });
            if (input == valueNode.inputs.end() ||
                input->valueType != targetType) {
                return {false, {}};
            }

            const MaterialGraphValueOperand& operand = input->operand;
            if (operand.connected) {
                if (!operand.hasSourceNodeIndex ||
                    operand.sourceNodeIndex >= result.valueProgram.nodes.size()) {
                    return {false, {}};
                }
                const MaterialGraphValueNode& sourceNode =
                    result.valueProgram.nodes[operand.sourceNodeIndex];
                if (sourceNode.nodeId != operand.sourceNodeId) {
                    return {false, {}};
                }
                const auto output = std::find_if(
                    sourceNode.outputs.begin(), sourceNode.outputs.end(),
                    [&operand](const MaterialGraphValueOutput& candidate) {
                        return candidate.socketId == operand.sourceOutput;
                    });
                if (output == sourceNode.outputs.end() ||
                    output->valueType != operand.sourceType) {
                    return {false, {}};
                }
                const std::string sourceExpression =
                    sanitizeShaderId(sourceNode.nodeId) + "_" +
                    operand.sourceOutput;
                return {true, matConvert(sourceExpression,
                                         operand.sourceType, targetType,
                                         fallback)};
            }

            if (!operand.hasDefaultValue) {
                return operand.usesNodeSemanticDefault
                           ? std::pair<bool, std::string>{true, fallback}
                           : std::pair<bool, std::string>{false, {}};
            }

            std::string defaultExpression;
            switch (input->valueType) {
                case PinType::Float:
                    defaultExpression =
                        matFloatLit(operand.defaultValue[0]);
                    break;
                case PinType::Vector2:
                    defaultExpression = shaderFmt(
                        "float2({0}, {1})",
                        matFloatLit(operand.defaultValue[0]),
                        matFloatLit(operand.defaultValue[1]));
                    break;
                case PinType::Vector3:
                    defaultExpression = shaderFmt(
                        "float3({0}, {1}, {2})",
                        matFloatLit(operand.defaultValue[0]),
                        matFloatLit(operand.defaultValue[1]),
                        matFloatLit(operand.defaultValue[2]));
                    break;
                case PinType::Vector4:
                    defaultExpression = matFloat4Lit(
                        operand.defaultValue[0], operand.defaultValue[1],
                        operand.defaultValue[2], operand.defaultValue[3]);
                    break;
                case PinType::Texture2D:
                case PinType::Shader:
                    return {false, {}};
            }
            return {true, matConvert(defaultExpression, input->valueType,
                                     targetType, fallback)};
        };
        const auto typedOperationV1Matches = [](
            const MaterialGraphValueNode& valueNode,
            const char* semanticId) {
            const auto* descriptor = findMaterialGraphValueOperationDescriptor(
                valueNode.operation, valueNode.operationSchemaVersion);
            return descriptor && descriptor->semanticId &&
                   valueNode.operationSchemaVersion == 1u &&
                   valueNode.operationSemanticId == descriptor->semanticId &&
                   valueNode.operationSemanticId == semanticId;
        };
        const auto typedNumberParameter = [](
            const MaterialGraphValueNode& valueNode, const char* path)
                -> std::pair<bool, double> {
            const auto parameter = std::find_if(
                valueNode.parameters.begin(), valueNode.parameters.end(),
                [path](const MaterialGraphValueParameter& candidate) {
                    return candidate.path == path;
                });
            if (parameter == valueNode.parameters.end() ||
                parameter->kind != MaterialGraphValueParameterKind::Number ||
                !std::isfinite(parameter->numberValue)) {
                return {false, 0.0};
            }
            return {true, parameter->numberValue};
        };
        const auto typedIntegerParameter = [&typedNumberParameter](
            const MaterialGraphValueNode& valueNode, const char* path,
            int minimum, int maximum) -> std::pair<bool, int> {
            const auto number = typedNumberParameter(valueNode, path);
            if (!number.first || number.second < minimum ||
                number.second > maximum) {
                return {false, 0};
            }
            const int integer = static_cast<int>(number.second);
            if (static_cast<double>(integer) != number.second) {
                return {false, 0};
            }
            return {true, integer};
        };
        const auto typedBooleanParameter = [](
            const MaterialGraphValueNode& valueNode, const char* path)
                -> std::pair<bool, bool> {
            const auto parameter = std::find_if(
                valueNode.parameters.begin(), valueNode.parameters.end(),
                [path](const MaterialGraphValueParameter& candidate) {
                    return candidate.path == path;
                });
            if (parameter == valueNode.parameters.end() ||
                parameter->kind != MaterialGraphValueParameterKind::Boolean) {
                return {false, false};
            }
            return {true, parameter->booleanValue};
        };
        for (const ShaderNodeBase* node : order) {
            const MaterialGraphValueNode* typedNode =
                typedValueNodeFor(node);
            const std::string sid =
                typedNode
                    ? sanitizeShaderId(typedNode->nodeId)
                    : sanitizeShaderId(node->id);
            if ((!typedNode && node != root &&
                 !isSurfaceProgramNode(node)) ||
                (typedNode && typedNode->operation !=
                                  matNodeTypeName(node))) {
                return fail("material value node does not match its typed IR");
            }
            if (typedNode && typedNode->operation == "Value") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.constant.scalar")) {
                    return fail("unsupported typed Value operation contract");
                }
                const auto value = typedNumberParameter(*typedNode, "/value");
                if (!value.first) {
                    return fail("typed Value parameter is invalid");
                }
                block += shaderFmt("    float {0}_Value = {1};\n", sid,
                                     matFloatLit(static_cast<float>(value.second)));
            } else if (typedNode && typedNode->operation == "RGB") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.constant.color")) {
                    return fail("unsupported typed RGB operation contract");
                }
                const auto red = typedNumberParameter(*typedNode, "/r");
                const auto green = typedNumberParameter(*typedNode, "/g");
                const auto blue = typedNumberParameter(*typedNode, "/b");
                const auto alpha = typedNumberParameter(*typedNode, "/a");
                if (!red.first || !green.first || !blue.first || !alpha.first) {
                    return fail("typed RGB parameters are invalid");
                }
                block += shaderFmt("    float4 {0}_Color = {1};\n", sid,
                    matFloat4Lit(static_cast<float>(red.second),
                                 static_cast<float>(green.second),
                                 static_cast<float>(blue.second),
                                 static_cast<float>(alpha.second)));
            } else if (typedNode && typedNode->operation == "TexCoord") {
                if (!typedOperationV1Matches(
                        *typedNode,
                        "artifact.value.geometry.texture_coordinates")) {
                    return fail("unsupported typed TexCoord operation contract");
                }
                block += shaderFmt("    float2 {0}_UV = In.UV;\n", sid);
                block += shaderFmt("    float2 {0}_UV1 = In.UV1;\n", sid);
                block += shaderFmt("    float3 {0}_UV3 = float3(In.UV, 0.0f);\n", sid);
            } else if (const auto* n = dynamic_cast<const MappingNode*>(node)) {
                const std::string vector = resolver.valueExpr(
                    node, "Vector", PinType::Vector2, "In.UV");
                const std::string location = shaderFmt(
                    "float2({0},{1})", matFloatLit(n->offsetX), matFloatLit(n->offsetY));
                const std::string scaleFallback = shaderFmt(
                    "float2({0},{1})", matFloatLit(n->scaleX), matFloatLit(n->scaleY));
                const std::string scale = resolver.valueExpr(
                    node, "Scale", PinType::Vector2, scaleFallback);
                const std::string mappedLocation = resolver.valueExpr(
                    node, "Location", PinType::Vector2, location);
                const std::string angle = resolver.valueExpr(
                    node, "Rotation", PinType::Float,
                    matFloatLit(n->rotationRadians));
                const std::string cosine = shaderFmt("cos({0})", angle);
                const std::string sine = shaderFmt("sin({0})", angle);
                block += shaderFmt("    float2 {0}_Scaled = ({1} * {2});\n",
                                     sid, vector, scale);
                block += shaderFmt(
                    "    float2 {0}_Vector = float2(({1} * {0}_Scaled.x) - ({2} * {0}_Scaled.y), ({2} * {0}_Scaled.x) + ({1} * {0}_Scaled.y)) + {3};\n",
                    sid, cosine, sine, mappedLocation);
            } else if (typedNode && typedNode->operation == "Mapping3D") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.mapping")) {
                    return fail("unsupported typed Mapping 3D operation contract");
                }

                const auto mappingTypeParameter = typedIntegerParameter(
                    *typedNode, "/mappingType", 0, 3);
                if (!mappingTypeParameter.first) {
                    return fail("typed Mapping 3D mode parameter is invalid");
                }
                const int mappingType = mappingTypeParameter.second;

                const auto vectorInput = typedValueInputExpr(
                    *typedNode, "Vector", PinType::Vector3,
                    "float3(In.UV, 0.0f)");
                const auto rotationInput = typedValueInputExpr(
                    *typedNode, "Rotation", PinType::Vector3,
                    "float3(0.0f, 0.0f, 0.0f)");
                const auto scaleInput = typedValueInputExpr(
                    *typedNode, "Scale", PinType::Vector3,
                    "float3(1.0f, 1.0f, 1.0f)");
                if (!vectorInput.first || !rotationInput.first ||
                    !scaleInput.first) {
                    return fail("typed Mapping 3D value input is invalid");
                }
                const std::string& vector = vectorInput.second;
                const std::string& rotation = rotationInput.second;
                const std::string& scale = scaleInput.second;
                block += shaderFmt("    float3 {0}_VectorInput = ({1});\n",
                                     sid, vector);
                block += shaderFmt("    float3 {0}_Rotation = ({1});\n",
                                     sid, rotation);
                block += shaderFmt("    float3 {0}_Scale = ({1});\n",
                                     sid, scale);
                block += shaderFmt("    float3 {0}_Cos = cos({0}_Rotation);\n", sid);
                block += shaderFmt("    float3 {0}_Sin = sin({0}_Rotation);\n", sid);

                if (mappingType == 1) {
                    const auto locationInput = typedValueInputExpr(
                        *typedNode, "Location", PinType::Vector3,
                        "float3(0.0f, 0.0f, 0.0f)");
                    if (!locationInput.first) {
                        return fail("typed Mapping 3D Location input is invalid");
                    }
                    block += shaderFmt(
                        "    float3 {0}_Shifted = {1}_VectorInput - ({2});\n",
                        sid, sid, locationInput.second);
                    block += shaderFmt(
                        "    float3 {0}_InverseZ = float3({0}_Cos.z * {0}_Shifted.x + {0}_Sin.z * {0}_Shifted.y, -{0}_Sin.z * {0}_Shifted.x + {0}_Cos.z * {0}_Shifted.y, {0}_Shifted.z);\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_InverseY = float3({0}_Cos.y * {0}_InverseZ.x - {0}_Sin.y * {0}_InverseZ.z, {0}_InverseZ.y, {0}_Sin.y * {0}_InverseZ.x + {0}_Cos.y * {0}_InverseZ.z);\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_InverseX = float3({0}_InverseY.x, {0}_Cos.x * {0}_InverseY.y + {0}_Sin.x * {0}_InverseY.z, -{0}_Sin.x * {0}_InverseY.y + {0}_Cos.x * {0}_InverseY.z);\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_Vector = float3({0}_Scale.x == 0.0f ? 0.0f : {0}_InverseX.x / {0}_Scale.x, {0}_Scale.y == 0.0f ? 0.0f : {0}_InverseX.y / {0}_Scale.y, {0}_Scale.z == 0.0f ? 0.0f : {0}_InverseX.z / {0}_Scale.z);\n",
                        sid);
                } else {
                    if (mappingType == 3) {
                        block += shaderFmt(
                            "    float3 {0}_Scaled = float3({0}_Scale.x == 0.0f ? 0.0f : {0}_VectorInput.x / {0}_Scale.x, {0}_Scale.y == 0.0f ? 0.0f : {0}_VectorInput.y / {0}_Scale.y, {0}_Scale.z == 0.0f ? 0.0f : {0}_VectorInput.z / {0}_Scale.z);\n",
                            sid);
                    } else {
                        block += shaderFmt(
                            "    float3 {0}_Scaled = {0}_VectorInput * {0}_Scale;\n",
                            sid);
                    }
                    block += shaderFmt(
                        "    float3 {0}_RotatedX = float3({0}_Scaled.x, {0}_Cos.x * {0}_Scaled.y - {0}_Sin.x * {0}_Scaled.z, {0}_Sin.x * {0}_Scaled.y + {0}_Cos.x * {0}_Scaled.z);\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_RotatedY = float3({0}_Cos.y * {0}_RotatedX.x + {0}_Sin.y * {0}_RotatedX.z, {0}_RotatedX.y, -{0}_Sin.y * {0}_RotatedX.x + {0}_Cos.y * {0}_RotatedX.z);\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_RotatedZ = float3({0}_Cos.z * {0}_RotatedY.x - {0}_Sin.z * {0}_RotatedY.y, {0}_Sin.z * {0}_RotatedY.x + {0}_Cos.z * {0}_RotatedY.y, {0}_RotatedY.z);\n",
                        sid);
                    if (mappingType == 0) {
                        const auto locationInput = typedValueInputExpr(
                            *typedNode, "Location", PinType::Vector3,
                            "float3(0.0f, 0.0f, 0.0f)");
                        if (!locationInput.first) {
                            return fail("typed Mapping 3D Location input is invalid");
                        }
                        block += shaderFmt(
                            "    float3 {0}_Vector = {0}_RotatedZ + ({1});\n",
                            sid, locationInput.second);
                    } else if (mappingType == 3) {
                        block += shaderFmt(
                            "    float {0}_LengthSquared = dot({0}_RotatedZ, {0}_RotatedZ);\n",
                            sid);
                        block += shaderFmt(
                            "    float3 {0}_Vector = {0}_LengthSquared > 1e-20f ? {0}_RotatedZ * rsqrt({0}_LengthSquared) : float3(0.0f, 0.0f, 0.0f);\n",
                            sid);
                    } else {
                        block += shaderFmt(
                            "    float3 {0}_Vector = {0}_RotatedZ;\n", sid);
                    }
                }
            } else if (dynamic_cast<const GeometryNode*>(node)) {
                block += shaderFmt("    float3 {0}_Position = In.WorldPosition;\n", sid);
                block += shaderFmt("    float3 {0}_Normal = normalize(In.WorldNormal);\n", sid);
                block += shaderFmt("    float3 {0}_Incoming = normalize(In.WorldPosition - SceneCameraPosition.xyz);\n", sid);
            } else if (dynamic_cast<const FresnelNode*>(node)) {
                const std::string ior = resolver.valueExpr(
                    node, "IOR", PinType::Float, "1.45f");
                const std::string nrm = resolver.valueExpr(
                    node, "Normal", PinType::Vector3,
                    "normalize(In.WorldNormal)");
                block += shaderFmt("    float3 {0}_N = normalize({1});\n", sid, nrm);
                block += shaderFmt("    float3 {0}_V = normalize(SceneCameraPosition.xyz - In.WorldPosition);\n", sid);
                block += shaderFmt("    float {0}_ior = max({1}, 1.0f);\n", sid, ior);
                block += shaderFmt("    float {0}_f0 = ({0}_ior - 1.0f) * ({0}_ior - 1.0f) / (({0}_ior + 1.0f) * ({0}_ior + 1.0f));\n", sid);
                block += shaderFmt("    float {0}_Fac = saturate({0}_f0 + (1.0f - {0}_f0) * pow(1.0f - saturate(dot({0}_N, {0}_V)), 5.0f));\n", sid);
            } else if (dynamic_cast<const LayerWeightNode*>(node)) {
                const std::string blend = resolver.valueExpr(
                    node, "Blend", PinType::Float, "0.5f");
                const std::string nrm = resolver.valueExpr(
                    node, "Normal", PinType::Vector3,
                    "normalize(In.WorldNormal)");
                block += shaderFmt("    float3 {0}_N = normalize({1});\n", sid, nrm);
                block += shaderFmt("    float3 {0}_V = normalize(SceneCameraPosition.xyz - In.WorldPosition);\n", sid);
                block += shaderFmt("    float {0}_ndv = saturate(dot({0}_N, {0}_V));\n", sid);
                block += shaderFmt("    float {0}_Fresnel = saturate(0.033735f + (1.0f - 0.033735f) * pow(1.0f - {0}_ndv, 5.0f));\n", sid);
                block += shaderFmt("    float {0}_exp = pow(2.0f, (0.5f - saturate({1})) * 4.0f);\n", sid, blend);
                block += shaderFmt("    float {0}_Facing = saturate(pow({0}_ndv, {0}_exp));\n", sid);
            } else if (dynamic_cast<const BlackbodyNode*>(node)) {
                const std::string temp = resolver.valueExpr(
                    node, "Temperature", PinType::Float, "1500.0f");
                block += shaderFmt("    float {0}_t = clamp(({1}) / 100.0f, 10.0f, 120.0f);\n", sid, temp);
                block += shaderFmt("    float {0}_r = ({0}_t <= 66.0f) ? 1.0f : saturate(1.29294f * pow(({0}_t - 60.0f), -0.1332048f));\n", sid);
                block += shaderFmt("    float {0}_g = ({0}_t <= 66.0f) ? saturate((0.3900816f * log({0}_t) - 0.6318414f)) : saturate(1.1298909f * pow(({0}_t - 60.0f), -0.07551485f));\n", sid);
                block += shaderFmt("    float {0}_b = ({0}_t >= 66.0f) ? 1.0f : ((({0}_t <= 19.0f) ? 0.0f : saturate(0.5432068f * log({0}_t - 10.0f) - 1.1962541f)));\n", sid);
                block += shaderFmt("    float4 {0}_Color = float4({0}_r, {0}_g, {0}_b, 1.0f);\n", sid);
            } else if (dynamic_cast<const NormalMapNode*>(node)) {
                const auto* normalMapNode =
                    static_cast<const NormalMapNode*>(node);
                const std::string strength = resolver.valueExpr(
                    node, "Strength", PinType::Float, "1.0f");
                const std::string color = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.5f,0.5f,1.0f,1.0f)");
                const std::string uv = resolver.valueExpr(
                    node, "UV", PinType::Vector2, "normalMapUv");
                block += shaderFmt(
                    "    float2 {0}_normalUv = {1};\n", sid, uv);
                block += shaderFmt("    float3 {0}_nm = ({1}).rgb * 2.0f - 1.0f;\n", sid, color);
                if (normalMapNode->convention ==
                    NormalMapNode::Convention::DirectX) {
                    block += shaderFmt("    {0}_nm.y = -{0}_nm.y;\n", sid);
                }
                block += shaderFmt(
                    "    float3 {0}_TangentEncoded = {0}_nm * 0.5f + 0.5f;\n",
                    sid);
                if (normalMapNode->space == NormalMapNode::Space::Tangent) {
                    block += shaderFmt(
                        "    {0}_nm.xy *= max(({1}), 0.0f);\n", sid, strength);
                    block += shaderFmt(
                        "    {0}_TangentEncoded = {0}_nm * 0.5f + 0.5f;\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_Normal = computeNormalMapped(In.WorldPosition, In.WorldNormal, {0}_normalUv, {0}_TangentEncoded, 1.0f, 1.0f);\n",
                        sid);
                } else {
                    block += shaderFmt(
                        "    float3 {0}_baseNormal = normalize(In.WorldNormal);\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_spaceNormal = {0}_nm;\n", sid);
                    if (normalMapNode->space == NormalMapNode::Space::Object) {
                        block += shaderFmt(
                            "    float3x3 {0}_objectNormalToWorld = float3x3(In.ObjectNormalToWorld0, In.ObjectNormalToWorld1, In.ObjectNormalToWorld2);\n",
                            sid);
                        block += shaderFmt(
                            "    {0}_spaceNormal = mul({0}_spaceNormal, {0}_objectNormalToWorld);\n",
                            sid);
                    }
                    block += shaderFmt(
                        "    {0}_spaceNormal = dot({0}_spaceNormal, {0}_spaceNormal) > 1e-12f ? normalize({0}_spaceNormal) : {0}_baseNormal;\n",
                        sid);
                    block += shaderFmt(
                        "    float3 {0}_mixedNormal = lerp({0}_baseNormal, {0}_spaceNormal, max(({1}), 0.0f));\n",
                        sid, strength);
                    block += shaderFmt(
                        "    float3 {0}_Normal = dot({0}_mixedNormal, {0}_mixedNormal) > 1e-12f ? normalize({0}_mixedNormal) : {0}_baseNormal;\n",
                        sid);
                }
            } else if (dynamic_cast<const BumpNode*>(node)) {
                const std::string strength = resolver.valueExpr(
                    node, "Strength", PinType::Float, "1.0f");
                const std::string dist = resolver.valueExpr(
                    node, "Distance", PinType::Float, "1.0f");
                const std::string height = resolver.valueExpr(
                    node, "Height", PinType::Float, "0.5f");
                const std::string nrm = resolver.valueExpr(
                    node, "Normal", PinType::Vector3,
                    "normalize(In.WorldNormal)");
                block += shaderFmt("    float3 {0}_N = normalize({1});\n", sid, nrm);
                block += shaderFmt("    float {0}_sx = ddx({1}) * ({2});\n", sid, height, strength);
                block += shaderFmt("    float {0}_sy = ddy({1}) * ({2});\n", sid, height, strength);
                block += shaderFmt("    float3 {0}_dpx = ddx(In.WorldPosition);\n", sid);
                block += shaderFmt("    float3 {0}_dpy = ddy(In.WorldPosition);\n", sid);
                block += shaderFmt("    float3 {0}_r1 = cross({0}_dpy, {0}_N);\n", sid);
                block += shaderFmt("    float3 {0}_r2 = cross({0}_N, {0}_dpx);\n", sid);
                block += shaderFmt("    float {0}_det = dot({0}_dpx, {0}_r1);\n", sid);
                block += shaderFmt("    float3 {0}_grad = sign({0}_det) * ({0}_sx * {0}_r1 + {0}_sy * {0}_r2);\n", sid);
                block += shaderFmt("    float3 {0}_Normal = normalize(abs({0}_det) * {0}_N - {0}_grad * ({1}));\n",
                                     sid, dist);
            } else if (dynamic_cast<const InvertNode*>(node)) {
                const std::string f = resolver.valueExpr(
                    node, "Fac", PinType::Float, "1.0f");
                const std::string c = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.0f,0.0f,0.0f,1.0f)");
                block += shaderFmt("    float {0}_f = saturate({1});\n", sid, f);
                block += shaderFmt("    float4 {0}_Color = lerp(({1}), float4(1.0f,1.0f,1.0f,1.0f) - ({1}), {0}_f);\n",
                                     sid, c);
            } else if (dynamic_cast<const GammaNode*>(node)) {
                const std::string g = resolver.valueExpr(
                    node, "Gamma", PinType::Float, "1.0f");
                const std::string c = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.5f,0.5f,0.5f,1.0f)");
                block += shaderFmt("    float {0}_g = max(({1}), 1e-5f);\n", sid, g);
                block += shaderFmt("    float3 {0}_gc = pow(max(({1}).rgb, float3(0.0f,0.0f,0.0f)), float3({0}_g, {0}_g, {0}_g));\n",
                                     sid, c);
                block += shaderFmt("    float4 {0}_Color = float4({0}_gc, ({1}).a);\n", sid, c);
            } else if (dynamic_cast<const HueSatValNode*>(node)) {
                const std::string h = resolver.valueExpr(
                    node, "Hue", PinType::Float, "0.5f");
                const std::string s = resolver.valueExpr(
                    node, "Saturation", PinType::Float, "1.0f");
                const std::string v = resolver.valueExpr(
                    node, "Value", PinType::Float, "1.0f");
                const std::string f = resolver.valueExpr(
                    node, "Fac", PinType::Float, "1.0f");
                const std::string c = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.8f,0.8f,0.8f,1.0f)");
                block += shaderFmt("    float3 {0}_hsv = artMatGraph_rgb2hsv(saturate(({1}).rgb));\n", sid, c);
                block += shaderFmt("    {0}_hsv.x = frac({0}_hsv.x + (({1}) - 0.5f));\n", sid, h);
                block += shaderFmt("    {0}_hsv.y = saturate({0}_hsv.y * ({1}));\n", sid, s);
                block += shaderFmt("    {0}_hsv.z = saturate({0}_hsv.z * ({1}));\n", sid, v);
                block += shaderFmt("    float3 {0}_adj = artMatGraph_hsv2rgb(saturate({0}_hsv));\n", sid);
                block += shaderFmt("    float4 {0}_Color = float4(lerp(({1}).rgb, {0}_adj, saturate({2})), ({1}).a);\n",
                                     sid, c, f);
            } else if (dynamic_cast<const LuminanceNode*>(node)) {
                const std::string c = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.0f,0.0f,0.0f,1.0f)");
                block += shaderFmt("    float {0}_Val = dot(({1}).rgb, float3(0.2126f, 0.7152f, 0.0722f));\n",
                                     sid, c);
            } else if (dynamic_cast<const SeparateColorNode*>(node)) {
                const auto* separateColor =
                    static_cast<const SeparateColorNode*>(node);
                const std::string c = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.0f,0.0f,0.0f,1.0f)");
                if (separateColor->mode == SeparateColorNode::Mode::RGB) {
                    block += shaderFmt("    float {0}_R = ({1}).r;\n", sid, c);
                    block += shaderFmt("    float {0}_G = ({1}).g;\n", sid, c);
                    block += shaderFmt("    float {0}_B = ({1}).b;\n", sid, c);
                } else if (separateColor->mode == SeparateColorNode::Mode::HSV) {
                    block += shaderFmt(
                        "    float3 {0}_hsv = artMatGraph_rgb2hsv(({1}).rgb);\n",
                        sid, c);
                    block += shaderFmt("    float {0}_H = {0}_hsv.x;\n", sid);
                    block += shaderFmt("    float {0}_S = {0}_hsv.y;\n", sid);
                    block += shaderFmt("    float {0}_V = {0}_hsv.z;\n", sid);
                } else {
                    block += shaderFmt(
                        "    float3 {0}_hsl = artMatGraph_rgb2hsl(({1}).rgb);\n",
                        sid, c);
                    block += shaderFmt("    float {0}_H = {0}_hsl.x;\n", sid);
                    block += shaderFmt("    float {0}_S = {0}_hsl.y;\n", sid);
                    block += shaderFmt("    float {0}_L = {0}_hsl.z;\n", sid);
                }
                block += shaderFmt("    float {0}_A = ({1}).a;\n", sid, c);
            } else if (const auto* combineColor =
                           dynamic_cast<const CombineColorNode*>(node)) {
                const auto channel = [&](const char* name,
                                         const char* fallback) {
                    return resolver.valueExpr(node, name, PinType::Float,
                                              fallback);
                };
                const std::string alpha = channel("Alpha", "1.0f");
                std::string color;
                if (combineColor->mode == CombineColorNode::Mode::RGB) {
                    color = shaderFmt(
                        "float4({0}, {1}, {2}, {3})",
                        channel("R", "0.0f"), channel("G", "0.0f"),
                        channel("B", "0.0f"), alpha);
                } else if (combineColor->mode == CombineColorNode::Mode::HSV) {
                    color = shaderFmt(
                        "float4(artMatGraph_hsv2rgb(float3(frac({0}), saturate({1}), {2})), {3})",
                        channel("H", "0.0f"), channel("S", "0.0f"),
                        channel("V", "0.0f"), alpha);
                } else {
                    color = shaderFmt(
                        "float4(artMatGraph_hsl2rgb(float3(frac({0}), {1}, {2})), {3})",
                        channel("H", "0.0f"), channel("S", "0.0f"),
                        channel("L", "0.5f"), alpha);
                }
                block += shaderFmt("    float4 {0}_Color = {1};\n",
                                     sid, color);
            } else if (typedNode && typedNode->operation == "SeparateXYZ") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.separate_xyz")) {
                    return fail("unsupported typed Separate XYZ operation contract");
                }
                const auto vectorInput = typedValueInputExpr(
                    *typedNode, "Vector", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                if (!vectorInput.first) {
                    return fail("typed Separate XYZ input is invalid");
                }
                const std::string& vector = vectorInput.second;
                block += shaderFmt("    float {0}_X = ({1}).x;\n", sid, vector);
                block += shaderFmt("    float {0}_Y = ({1}).y;\n", sid, vector);
                block += shaderFmt("    float {0}_Z = ({1}).z;\n", sid, vector);
            } else if (typedNode && typedNode->operation == "CombineXYZ") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.combine_xyz")) {
                    return fail("unsupported typed Combine XYZ operation contract");
                }
                const auto xInput = typedValueInputExpr(
                    *typedNode, "X", PinType::Float, "0.0f");
                const auto yInput = typedValueInputExpr(
                    *typedNode, "Y", PinType::Float, "0.0f");
                const auto zInput = typedValueInputExpr(
                    *typedNode, "Z", PinType::Float, "0.0f");
                if (!xInput.first || !yInput.first || !zInput.first) {
                    return fail("typed Combine XYZ input is invalid");
                }
                block += shaderFmt("    float3 {0}_Vector = float3({1}, {2}, {3});\n",
                                     sid, xInput.second, yInput.second,
                                     zInput.second);
            } else if (typedNode && typedNode->operation == "VectorMath") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.math")) {
                    return fail("unsupported typed Vector Math operation contract");
                }
                const auto operationParameter = typedIntegerParameter(
                    *typedNode, "/operation", 0, 29);
                if (!operationParameter.first) {
                    return fail("typed Vector Math operation parameter is invalid");
                }
                const auto operation = static_cast<VectorMathNode::Op>(
                    operationParameter.second);
                bool typedInputInvalid = false;
                const auto valueExpr = [&](const ShaderNodeBase*,
                                           const std::string& socketId,
                                           PinType valueType,
                                           const std::string& fallback) {
                    auto expression = typedValueInputExpr(
                        *typedNode, socketId, valueType, fallback);
                    if (!expression.first) {
                        typedInputInvalid = true;
                        return fallback;
                    }
                    return std::move(expression.second);
                };
                switch (operation) {
                    case VectorMathNode::Op::Add: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = ({1}) + ({2});\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Subtract: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = ({1}) - ({2});\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Multiply: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = ({1}) * ({2});\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Scale: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string scale = valueExpr(
                            node, "Scale", PinType::Float, "1.0f");
                        block += shaderFmt(
                            "    float3 {0}_Vector = ({1}) * ({2});\n",
                            sid, vector, scale);
                        break;
                    }
                    case VectorMathNode::Op::Dot: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float {0}_Value = dot(({1}), ({2}));\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Cross: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = cross(({1}), ({2}));\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Distance: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float {0}_Value = distance(({1}), ({2}));\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Length: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float {0}_Value = length({1});\n",
                            sid, vector);
                        break;
                    }
                    case VectorMathNode::Op::Normalize: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = float3(0.0f,0.0f,0.0f);\n"
                            "    float {0}_lengthSquared = dot(({1}), ({1}));\n"
                            "    if ({0}_lengthSquared > 0.0f) {{ {0}_Vector = ({1}) * rsqrt({0}_lengthSquared); }}\n",
                            sid, vector);
                        break;
                    }
                    case VectorMathNode::Op::Divide: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = float3(({2}).x != 0.0f ? ({1}).x / ({2}).x : 0.0f, ({2}).y != 0.0f ? ({1}).y / ({2}).y : 0.0f, ({2}).z != 0.0f ? ({1}).z / ({2}).z : 0.0f);\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::MultiplyAdd: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Multiplier", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string c = valueExpr(
                            node, "Addend", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = ({1}) * ({2}) + ({3});\n",
                            sid, a, b, c);
                        break;
                    }
                    case VectorMathNode::Op::Project: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float {0}_denom = dot(({2}), ({2}));\n"
                            "    float3 {0}_Vector = {0}_denom > 0.0f ? ({2}) * (dot(({1}), ({2})) / {0}_denom) : float3(0.0f,0.0f,0.0f);\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Reflect: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float {0}_denom = dot(({2}), ({2}));\n"
                            "    float3 {0}_Vector = {0}_denom > 0.0f ? ({1}) - (2.0f * dot(({1}), ({2})) / {0}_denom) * ({2}) : ({1});\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Refract: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string ior = valueExpr(
                            node, "IOR", PinType::Float, "1.0f");
                        block += shaderFmt(
                            "    float3 {0}_Vector = refract(({1}), ({2}), ({3}));\n",
                            sid, a, b, ior);
                        break;
                    }
                    case VectorMathNode::Op::Faceforward: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string incident = valueExpr(
                            node, "Incident", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string reference = valueExpr(
                            node, "Reference", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = dot(({1}), ({2})) < 0.0f ? ({3}) : -({3});\n",
                            sid, incident, reference, a);
                        break;
                    }
                    case VectorMathNode::Op::Absolute: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = abs({1});\n", sid, vector);
                        break;
                    }
                    case VectorMathNode::Op::Power: {
                        const std::string base = valueExpr(
                            node, "Base", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string exponent = valueExpr(
                            node, "Exponent", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = pow(({1}), ({2}));\n",
                            sid, base, exponent);
                        break;
                    }
                    case VectorMathNode::Op::Sign:
                    case VectorMathNode::Op::Minimum:
                    case VectorMathNode::Op::Maximum: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        if (operation == VectorMathNode::Op::Sign) {
                            block += shaderFmt(
                                "    float3 {0}_Vector = sign({1});\n",
                                sid, a);
                        } else {
                            const std::string b = valueExpr(
                                node, "Vector 2", PinType::Vector3,
                                "float3(0.0f,0.0f,0.0f)");
                            const char* function =
                                operation == VectorMathNode::Op::Minimum
                                    ? "min" : "max";
                            block += shaderFmt(
                                "    float3 {0}_Vector = {1}(({2}), ({3}));\n",
                                sid, function, a, b);
                        }
                        break;
                    }
                    case VectorMathNode::Op::Round:
                    case VectorMathNode::Op::Floor:
                    case VectorMathNode::Op::Ceil:
                    case VectorMathNode::Op::Fraction:
                    case VectorMathNode::Op::Sine:
                    case VectorMathNode::Op::Cosine:
                    case VectorMathNode::Op::Tangent: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const char* function = "floor";
                        std::string input = vector;
                        switch (operation) {
                            case VectorMathNode::Op::Round:
                                input = shaderFmt("({} + 0.5f)", vector);
                                break;
                            case VectorMathNode::Op::Ceil: function = "ceil"; break;
                            case VectorMathNode::Op::Fraction: function = "frac"; break;
                            case VectorMathNode::Op::Sine: function = "sin"; break;
                            case VectorMathNode::Op::Cosine: function = "cos"; break;
                            case VectorMathNode::Op::Tangent: function = "tan"; break;
                            default: break;
                        }
                        block += shaderFmt(
                            "    float3 {0}_Vector = {1}({2});\n",
                            sid, function, input);
                        break;
                    }
                    case VectorMathNode::Op::Modulo: {
                        const std::string a = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string b = valueExpr(
                            node, "Vector 2", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = float3(({2}).x != 0.0f ? fmod(({1}).x, ({2}).x) : 0.0f, ({2}).y != 0.0f ? fmod(({1}).y, ({2}).y) : 0.0f, ({2}).z != 0.0f ? fmod(({1}).z, ({2}).z) : 0.0f);\n",
                            sid, a, b);
                        break;
                    }
                    case VectorMathNode::Op::Wrap: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string maximum = valueExpr(
                            node, "Max", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string minimum = valueExpr(
                            node, "Min", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_range = ({1}) - ({2});\n"
                            "    float3 {0}_Vector = float3({0}_range.x != 0.0f ? ({3}).x - {0}_range.x * floor((({3}).x - ({2}).x) / {0}_range.x) : ({2}).x, {0}_range.y != 0.0f ? ({3}).y - {0}_range.y * floor((({3}).y - ({2}).y) / {0}_range.y) : ({2}).y, {0}_range.z != 0.0f ? ({3}).z - {0}_range.z * floor((({3}).z - ({2}).z) / {0}_range.z) : ({2}).z);\n",
                            sid, maximum, minimum, vector);
                        break;
                    }
                    case VectorMathNode::Op::Snap: {
                        const std::string vector = valueExpr(
                            node, "Vector", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        const std::string increment = valueExpr(
                            node, "Increment", PinType::Vector3,
                            "float3(0.0f,0.0f,0.0f)");
                        block += shaderFmt(
                            "    float3 {0}_Vector = float3(({2}).x != 0.0f ? floor(({1}).x / ({2}).x) * ({2}).x : 0.0f, ({2}).y != 0.0f ? floor(({1}).y / ({2}).y) * ({2}).y : 0.0f, ({2}).z != 0.0f ? floor(({1}).z / ({2}).z) * ({2}).z : 0.0f);\n",
                            sid, vector, increment);
                        break;
                    }
                }
                if (typedInputInvalid) {
                    return fail("typed Vector Math input is invalid");
                }
            } else if (typedNode && typedNode->operation == "Vector3Scale") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.scale")) {
                    return fail("unsupported typed Vector Scale operation contract");
                }
                const auto vectorInput = typedValueInputExpr(
                    *typedNode, "Vector", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                const auto scaleInput = typedValueInputExpr(
                    *typedNode, "Scale", PinType::Float, "1.0f");
                if (!vectorInput.first || !scaleInput.first) {
                    return fail("typed Vector Scale input is invalid");
                }
                block += shaderFmt(
                    "    float3 {0}_Vector = ({1}) * ({2});\n",
                    sid, vectorInput.second, scaleInput.second);
            } else if (typedNode && typedNode->operation == "Vector3Dot") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.dot")) {
                    return fail("unsupported typed Vector Dot operation contract");
                }
                const auto aInput = typedValueInputExpr(
                    *typedNode, "A", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                const auto bInput = typedValueInputExpr(
                    *typedNode, "B", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                if (!aInput.first || !bInput.first) {
                    return fail("typed Vector Dot input is invalid");
                }
                block += shaderFmt(
                    "    float {0}_Value = dot(({1}), ({2}));\n",
                    sid, aInput.second, bInput.second);
            } else if (typedNode && typedNode->operation == "Vector3Cross") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.cross")) {
                    return fail("unsupported typed Vector Cross operation contract");
                }
                const auto aInput = typedValueInputExpr(
                    *typedNode, "A", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                const auto bInput = typedValueInputExpr(
                    *typedNode, "B", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                if (!aInput.first || !bInput.first) {
                    return fail("typed Vector Cross input is invalid");
                }
                block += shaderFmt(
                    "    float3 {0}_Vector = cross(({1}), ({2}));\n",
                    sid, aInput.second, bInput.second);
            } else if (typedNode && typedNode->operation == "Vector3Distance") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.distance")) {
                    return fail("unsupported typed Vector Distance operation contract");
                }
                const auto aInput = typedValueInputExpr(
                    *typedNode, "A", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                const auto bInput = typedValueInputExpr(
                    *typedNode, "B", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                if (!aInput.first || !bInput.first) {
                    return fail("typed Vector Distance input is invalid");
                }
                block += shaderFmt(
                    "    float {0}_Value = distance(({1}), ({2}));\n",
                    sid, aInput.second, bInput.second);
            } else if (typedNode && typedNode->operation == "Vector3Length") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.length")) {
                    return fail("unsupported typed Vector Length operation contract");
                }
                const auto vectorInput = typedValueInputExpr(
                    *typedNode, "Vector", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                if (!vectorInput.first) {
                    return fail("typed Vector Length input is invalid");
                }
                block += shaderFmt(
                    "    float {0}_Value = length({1});\n",
                    sid, vectorInput.second);
            } else if (typedNode && typedNode->operation == "Vector3Normalize") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.vector3.normalize")) {
                    return fail("unsupported typed Vector Normalize operation contract");
                }
                const auto vectorInput = typedValueInputExpr(
                    *typedNode, "Vector", PinType::Vector3,
                    "float3(0.0f,0.0f,0.0f)");
                if (!vectorInput.first) {
                    return fail("typed Vector Normalize input is invalid");
                }
                block += shaderFmt(
                    "    float3 {0}_Vector = float3(0.0f,0.0f,0.0f);\n"
                    "    float {0}_lengthSquared = dot(({1}), ({1}));\n"
                    "    if ({0}_lengthSquared > 0.0f) {{ {0}_Vector = ({1}) * rsqrt({0}_lengthSquared); }}\n",
                    sid, vectorInput.second);
            } else if (const auto* n = dynamic_cast<const MapRangeNode*>(node)) {
                const std::string v = resolver.valueExpr(
                    node, "Value", PinType::Float, "1.0f");
                const std::string fmin = resolver.valueExpr(
                    node, "FromMin", PinType::Float, "0.0f");
                const std::string fmax = resolver.valueExpr(
                    node, "FromMax", PinType::Float, "1.0f");
                const std::string tmin = resolver.valueExpr(
                    node, "ToMin", PinType::Float, "0.0f");
                const std::string tmax = resolver.valueExpr(
                    node, "ToMax", PinType::Float, "1.0f");
                const std::string steps = resolver.valueExpr(
                    node, "Steps", PinType::Float, "4.0f");
                block += shaderFmt("    float {0}_span = ({1}) - ({2});\n", sid, fmax, fmin);
                block += shaderFmt("    {0}_span = (abs({0}_span) < 1e-5f) ? 1.0f : {0}_span;\n", sid);
                block += shaderFmt("    float {0}_t = (({1}) - ({2})) / {0}_span;\n", sid, v, fmin);
                std::string shaped;
                switch (n->interp) {
                    case MapRangeNode::Interp::Stepped:
                        shaped = shaderFmt("(floor(saturate({0}_t) * max(floor({1}), 1.0f)) / max(floor({1}), 1.0f))", sid, steps);
                        break;
                    case MapRangeNode::Interp::SmoothStep:
                        shaped = shaderFmt("(({0}_t) * ({0}_t) * (3.0f - 2.0f * ({0}_t)))", sid);
                        break;
                    case MapRangeNode::Interp::SmootherStep:
                        shaped = shaderFmt("(({0}_t) * ({0}_t) * ({0}_t) * (({0}_t) * (({0}_t) * 6.0f - 15.0f) + 10.0f))", sid);
                        break;
                    case MapRangeNode::Interp::Linear:
                    default:
                        shaped = shaderFmt("({0}_t)", sid);
                        break;
                }
                std::string mapped = shaderFmt("(({0}) + ({1}) * (({2}) - ({0})))", tmin, shaped, tmax);
                if (n->clampRange) {
                    mapped = shaderFmt("(clamp(({0}), min(({1}), ({2})), max(({1}), ({2}))))",
                                         mapped, tmin, tmax);
                }
                block += shaderFmt("    float {0}_Result = {1};\n", sid, mapped);
            } else if (dynamic_cast<const ClampNode*>(node)) {
                const std::string v = resolver.valueExpr(
                    node, "Value", PinType::Float, "0.0f");
                const std::string mn = resolver.valueExpr(
                    node, "Min", PinType::Float, "0.0f");
                const std::string mx = resolver.valueExpr(
                    node, "Max", PinType::Float, "1.0f");
                block += shaderFmt("    float {0}_Result = clamp(({1}), min(({2}), ({3})), max(({2}), ({3})));\n",
                                     sid, v, mn, mx);
            } else if (const auto* n = dynamic_cast<const ImageTextureNode*>(node)) {
                const std::string uv = resolver.valueExpr(
                    node, "UV", PinType::Vector2, "In.UV");
                std::string tex;
                if (!n->assetId.empty()) {
                    unsigned int resourceIndex = result.textureResourceCount;
                    for (unsigned int index = 0;
                         index < result.textureResourceCount; ++index) {
                        const auto& resource = result.textureResources[index];
                        if (resource.assetId == n->assetId &&
                            resource.srgb == n->srgb) {
                            resourceIndex = index;
                            break;
                        }
                    }
                    if (resourceIndex == result.textureResourceCount) {
                        if (result.textureResourceCount >=
                            MaxMaterialGraphTextureResources) {
                            return fail("material graph exceeds the 8 image resource limit");
                        }
                        result.textureResources[result.textureResourceCount++] =
                            MaterialGraphTextureResource{n->assetId, n->srgb};
                    }
                    tex = "g_MaterialGraphTexture" +
                          std::to_string(resourceIndex);
                } else {
                    switch (n->slot) {
                    case ImageTextureNode::Slot::Opacity:
                        tex = "g_OpacityTexture";
                        break;
                    case ImageTextureNode::Slot::Emission:
                        tex = "g_EmissionTexture";
                        break;
                    case ImageTextureNode::Slot::MetallicRoughness:
                        tex = "g_MetallicRoughnessTexture";
                        break;
                    case ImageTextureNode::Slot::Normal:
                        tex = "g_NormalTexture";
                        break;
                    case ImageTextureNode::Slot::Occlusion:
                        tex = "g_OcclusionTexture";
                        break;
                    case ImageTextureNode::Slot::BaseColor:
                    default:
                        tex = "g_BaseColorTexture";
                        break;
                    }
                }
                block += shaderFmt("    float4 {0}_Color = {1}.Sample(g_BaseColorSampler, {2});\n",
                                     sid, tex, uv);
                block += shaderFmt("    float {0}_Alpha = {0}_Color.a;\n", sid);
            } else if (dynamic_cast<const NoiseTextureNode*>(node)) {
                const std::string vec = resolver.valueExpr(
                    node, "Vector", PinType::Vector2, "In.UV");
                const std::string scale = resolver.valueExpr(
                    node, "Scale", PinType::Float, "5.0f");
                block += shaderFmt("    float2 {0}_p = ({1}) * max({2}, 0.001f);\n",
                                     sid, vec, scale);
                block += shaderFmt("    float {0}_Fac = artMatGraph_fbm4({0}_p);\n", sid);
                block += shaderFmt("    float4 {0}_Color = float4({0}_Fac, {0}_Fac, {0}_Fac, 1.0f);\n", sid);
            } else if (dynamic_cast<const VoronoiTextureNode*>(node)) {
                const std::string vec = resolver.valueExpr(
                    node, "Vector", PinType::Vector2, "In.UV");
                const std::string scale = resolver.valueExpr(
                    node, "Scale", PinType::Float, "5.0f");
                block += shaderFmt("    float2 {0}_p = ({1}) * max({2}, 0.001f);\n",
                                     sid, vec, scale);
                block += shaderFmt("    float {0}_Distance = 0.0f;\n", sid);
                block += shaderFmt("    float3 {0}_cell = float3(0.0f, 0.0f, 0.0f);\n", sid);
                block += shaderFmt("    artMatGraph_voronoi({0}_p, {0}_Distance, {0}_cell);\n", sid);
                block += shaderFmt("    float4 {0}_Color = float4({0}_cell, 1.0f);\n", sid);
            } else if (dynamic_cast<const CheckerTextureNode*>(node)) {
                const std::string vec = resolver.valueExpr(
                    node, "Vector", PinType::Vector3, "float3(In.UV, 0.0f)");
                const std::string color1 = resolver.valueExpr(
                    node, "Color1", PinType::Vector4,
                    "float4(0.8f,0.8f,0.8f,1.0f)");
                const std::string color2 = resolver.valueExpr(
                    node, "Color2", PinType::Vector4,
                    "float4(0.2f,0.2f,0.2f,1.0f)");
                const std::string scale = resolver.valueExpr(
                    node, "Scale", PinType::Float, "5.0f");
                block += shaderFmt(
                    "    float3 {0}_p = (({1}) * ({2}) + 0.000001f) * 0.999999f;\n",
                    sid, vec, scale);
                block += shaderFmt(
                    "    float3 {0}_cell = abs(floor({0}_p));\n", sid);
                block += shaderFmt(
                    "    float3 {0}_parity = fmod({0}_cell, 2.0f);\n", sid);
                block += shaderFmt(
                    "    float {0}_Fac = fmod({0}_parity.x + {0}_parity.y + {0}_parity.z, 2.0f) == 1.0f ? 1.0f : 0.0f;\n",
                    sid);
                block += shaderFmt(
                    "    float4 {0}_Color = {0}_Fac == 1.0f ? ({1}) : ({2});\n",
                    sid, color1, color2);
            } else if (const auto* n = dynamic_cast<const GradientTextureNode*>(node)) {
                const std::string vec = resolver.valueExpr(
                    node, "Vector", PinType::Vector3, "float3(In.UV, 0.0f)");
                block += shaderFmt("    float3 {0}_vector = ({1});\n", sid, vec);
                switch (n->gradientType) {
                    case GradientTextureNode::Type::Linear:
                        block += shaderFmt("    float {0}_Fac = {0}_vector.x;\n", sid);
                        break;
                    case GradientTextureNode::Type::Quadratic:
                        block += shaderFmt(
                            "    float {0}_Fac = {0}_vector.x * {0}_vector.x;\n", sid);
                        break;
                    case GradientTextureNode::Type::Easing:
                        block += shaderFmt("    float {0}_x = saturate({0}_vector.x);\n", sid);
                        block += shaderFmt(
                            "    float {0}_Fac = {0}_x * {0}_x * (3.0f - 2.0f * {0}_x);\n",
                            sid);
                        break;
                    case GradientTextureNode::Type::Diagonal:
                        block += shaderFmt(
                            "    float {0}_Fac = saturate(({0}_vector.x + {0}_vector.y) * 0.5f);\n",
                            sid);
                        break;
                    case GradientTextureNode::Type::Radial:
                        block += shaderFmt(
                            "    float {0}_Fac = atan2({0}_vector.y, {0}_vector.x) / 6.2831853071795864769f + 0.5f;\n",
                            sid);
                        break;
                    case GradientTextureNode::Type::QuadraticSphere:
                        block += shaderFmt(
                            "    float {0}_radius = max(0.999999f - length({0}_vector), 0.0f);\n",
                            sid);
                        block += shaderFmt(
                            "    float {0}_Fac = {0}_radius * {0}_radius;\n", sid);
                        break;
                    case GradientTextureNode::Type::Spherical:
                        block += shaderFmt(
                            "    float {0}_Fac = max(0.999999f - length({0}_vector), 0.0f);\n",
                            sid);
                        break;
                }
                block += shaderFmt(
                    "    float4 {0}_Color = float4({0}_Fac, {0}_Fac, {0}_Fac, 1.0f);\n",
                    sid);
            } else if (const auto* n = dynamic_cast<const MixRGBNode*>(node)) {
                const std::string f = resolver.valueExpr(
                    node, "Fac", PinType::Float, "0.5f");
                const std::string c1 = resolver.valueExpr(
                    node, "Color1", PinType::Vector4,
                    "float4(0.5f,0.5f,0.5f,1.0f)");
                const std::string c2 = resolver.valueExpr(
                    node, "Color2", PinType::Vector4,
                    "float4(1.0f,1.0f,1.0f,1.0f)");
                block += shaderFmt("    float {0}_f = {1};\n", sid,
                                     n->clampFactor ? shaderFmt("saturate({0})", f) : f);
                block += shaderFmt("    float3 {0}_a = ({1}).rgb;\n", sid, c1);
                block += shaderFmt("    float3 {0}_b = ({1}).rgb;\n", sid, c2);
                std::string blendRGB;
                switch (n->blend) {
                    case MixRGBNode::Blend::Add:
                        blendRGB = shaderFmt("({0}_a + {0}_b)", sid);
                        break;
                    case MixRGBNode::Blend::Multiply:
                        blendRGB = shaderFmt("({0}_a * {0}_b)", sid);
                        break;
                    case MixRGBNode::Blend::Screen:
                        blendRGB = shaderFmt("(1.0f - (1.0f - {0}_a) * (1.0f - {0}_b))", sid);
                        break;
                    case MixRGBNode::Blend::Overlay:
                        blendRGB = shaderFmt("(lerp(2.0f * {0}_a * {0}_b, 1.0f - 2.0f * (1.0f - {0}_a) * (1.0f - {0}_b), step(0.5f, {0}_a)))", sid);
                        break;
                    case MixRGBNode::Blend::Darken:
                        blendRGB = shaderFmt("(min({0}_a, {0}_b))", sid);
                        break;
                    case MixRGBNode::Blend::Lighten:
                        blendRGB = shaderFmt("(max({0}_a, {0}_b))", sid);
                        break;
                    case MixRGBNode::Blend::Difference:
                        blendRGB = shaderFmt("(abs({0}_a - {0}_b))", sid);
                        break;
                    case MixRGBNode::Blend::Mix:
                    default:
                        blendRGB = shaderFmt("{0}_b", sid);
                        break;
                }
                std::string mixed = shaderFmt("lerp({0}_a, {1}, {0}_f)", sid, blendRGB);
                if (n->clampResult) {
                    mixed = shaderFmt("saturate({0})", mixed);
                }
                block += shaderFmt("    float3 {0}_rgb = {1};\n", sid, mixed);
                block += shaderFmt("    float4 {0}_Color = float4({0}_rgb, lerp(({1}).a, ({2}).a, {0}_f));\n",
                                     sid, c1, c2);
            } else if (const auto* n = dynamic_cast<const ColorRampNode*>(node)) {
                const std::string f = resolver.valueExpr(
                    node, "Fac", PinType::Float, "0.5f");
                // Copy + sort + sanitize stops in C++ so HLSL stays branch-light.
                struct RampStop { float p, r, g, b, a; };
                std::vector<RampStop> ramp;
                ramp.reserve(n->stops.size());
                for (const auto& s : n->stops) {
                    float p = std::isfinite(s.pos) ? std::clamp(s.pos, 0.0f, 1.0f) : 0.0f;
                    ramp.push_back(RampStop{
                        p,
                        std::isfinite(s.r) ? s.r : 0.0f,
                        std::isfinite(s.g) ? s.g : 0.0f,
                        std::isfinite(s.b) ? s.b : 0.0f,
                        std::isfinite(s.a) ? s.a : 1.0f});
                }
                // Preserve authored order for coincident stops. This makes the
                // exact-boundary winner stable across standard-library sort
                // implementations and matches the graph's documented tie rule.
                std::stable_sort(
                    ramp.begin(), ramp.end(),
                    [](const RampStop& l, const RampStop& r) {
                        return l.p < r.p;
                    });
                if (ramp.empty()) {
                    block += shaderFmt("    float4 {0}_Color = float4(0.0f,0.0f,0.0f,1.0f);\n", sid);
                    block += shaderFmt("    float {0}_Alpha = 1.0f;\n", sid);
                } else if (ramp.size() == 1) {
                    block += shaderFmt("    float4 {0}_Color = {1};\n", sid,
                                         matFloat4Lit(ramp[0].r, ramp[0].g, ramp[0].b, ramp[0].a));
                    block += shaderFmt("    float {0}_Alpha = {1};\n", sid,
                                         matFloatLit(ramp[0].a));
                } else {
                    block += shaderFmt("    float {0}_t = saturate({1});\n", sid, f);
                    const auto& first = ramp.front();
                    block += shaderFmt("    float4 {0}_ramp = {1};\n", sid,
                                         matFloat4Lit(first.r, first.g, first.b, first.a));
                    for (size_t si = 1; si < ramp.size(); ++si) {
                        const auto& p0 = ramp[si - 1];
                        const auto& p1 = ramp[si];
                        const float span = p1.p - p0.p;
                        std::string t;
                        if (n->interp == ColorRampNode::Interp::Constant) {
                            t = shaderFmt("step({0}, {1}_t)", matFloatLit(p1.p), sid);
                        } else if (span <= 0.0f) {
                            // A coincident stop is a discontinuity, not a
                            // narrow ramp. At the exact position step selects
                            // this stop; stable ordering lets later authored
                            // stops at that position win in sequence.
                            t = shaderFmt("step({0}, {1}_t)", matFloatLit(p1.p), sid);
                        } else {
                            t = shaderFmt("saturate(({0}_t - {1}) / {2})",
                                            sid, matFloatLit(p0.p), matFloatLit(span));
                            if (n->interp == ColorRampNode::Interp::Ease) {
                                t = shaderFmt("({0} * {0} * (3.0f - 2.0f * {0}))", t);
                            }
                        }
                        block += shaderFmt("    {0}_ramp = lerp({0}_ramp, {1}, {2});\n",
                                             sid, matFloat4Lit(p1.r, p1.g, p1.b, p1.a), t);
                    }
                    block += shaderFmt("    float4 {0}_Color = {0}_ramp;\n", sid);
                    block += shaderFmt("    float {0}_Alpha = {0}_ramp.a;\n", sid);
                }
            } else if (typedNode && typedNode->operation == "Math") {
                if (!typedOperationV1Matches(
                        *typedNode, "artifact.value.math.scalar")) {
                    return fail("unsupported typed Math operation contract");
                }
                const auto operationParameter = typedIntegerParameter(
                    *typedNode, "/op", 0, 16);
                const auto clampParameter =
                    typedBooleanParameter(*typedNode, "/clamp");
                if (!operationParameter.first || !clampParameter.first) {
                    return fail("typed Math parameters are invalid");
                }
                const auto operation = static_cast<MathNode::Op>(
                    operationParameter.second);
                const bool clampResult = clampParameter.second;
                bool typedInputInvalid = false;
                const auto valueExpr = [&](const ShaderNodeBase*,
                                           const std::string& socketId,
                                           PinType valueType,
                                           const std::string& fallback) {
                    auto expression = typedValueInputExpr(
                        *typedNode, socketId, valueType, fallback);
                    if (!expression.first) {
                        typedInputInvalid = true;
                        return fallback;
                    }
                    return std::move(expression.second);
                };
                const std::string a = valueExpr(
                    node, "A", PinType::Vector4,
                    "float4(0.5f,0.5f,0.5f,0.5f)");
                std::string expr;
                const auto twoOp = [&](const std::string& dfltB) {
                    return valueExpr(node, "B", PinType::Vector4, dfltB);
                };
                switch (operation) {
                    case MathNode::Op::Add:
                        expr = shaderFmt("({0} + {1})", a, twoOp("float4(0.0f,0.0f,0.0f,0.0f)"));
                        break;
                    case MathNode::Op::Subtract:
                        expr = shaderFmt("({0} - {1})", a, twoOp("float4(0.0f,0.0f,0.0f,0.0f)"));
                        break;
                    case MathNode::Op::Multiply:
                        expr = shaderFmt("({0} * {1})", a, twoOp("float4(1.0f,1.0f,1.0f,1.0f)"));
                        break;
                    case MathNode::Op::Divide:
                        expr = shaderFmt("({0} / max({1}, float4(1e-5f,1e-5f,1e-5f,1e-5f)))", a,
                                           twoOp("float4(1.0f,1.0f,1.0f,1.0f)"));
                        break;
                    case MathNode::Op::Mix: {
                        const std::string f = valueExpr(
                            node, "Fac", PinType::Float, "0.5f");
                        expr = shaderFmt("(lerp({0}, {1}, saturate({2})))", a,
                                           twoOp("float4(0.0f,0.0f,0.0f,0.0f)"), f);
                        break;
                    }
                    case MathNode::Op::Sine:
                        expr = shaderFmt("(sin({0}))", a);
                        break;
                    case MathNode::Op::Cosine:
                        expr = shaderFmt("(cos({0}))", a);
                        break;
                    case MathNode::Op::Power:
                        // pow() is undefined for negative bases; clamp like
                        // the fixed path does for roughness-style inputs.
                        expr = shaderFmt("(pow(max(({0}), float4(0.0f,0.0f,0.0f,0.0f)), ({1})))",
                                           a, twoOp("float4(1.0f,1.0f,1.0f,1.0f)"));
                        break;
                    case MathNode::Op::Minimum:
                        expr = shaderFmt("(min({0}, {1}))", a,
                                           twoOp("float4(0.0f,0.0f,0.0f,0.0f)"));
                        break;
                    case MathNode::Op::Maximum:
                        expr = shaderFmt("(max({0}, {1}))", a,
                                           twoOp("float4(0.0f,0.0f,0.0f,0.0f)"));
                        break;
                    case MathNode::Op::LessThan: {
                        // HLSL ternary needs scalar conditions: stage temps.
                        const std::string b = twoOp("float4(0.0f,0.0f,0.0f,0.0f)");
                        block += shaderFmt("    float4 {0}_la = {1};\n", sid, a);
                        block += shaderFmt("    float4 {0}_lb = {1};\n", sid, b);
                        expr = shaderFmt("float4({0}_la.x < {0}_lb.x ? 1.0f : 0.0f, {0}_la.y < {0}_lb.y ? 1.0f : 0.0f, {0}_la.z < {0}_lb.z ? 1.0f : 0.0f, {0}_la.w < {0}_lb.w ? 1.0f : 0.0f)", sid);
                        break;
                    }
                    case MathNode::Op::GreaterThan: {
                        const std::string b = twoOp("float4(0.0f,0.0f,0.0f,0.0f)");
                        block += shaderFmt("    float4 {0}_la = {1};\n", sid, a);
                        block += shaderFmt("    float4 {0}_lb = {1};\n", sid, b);
                        expr = shaderFmt("float4({0}_la.x > {0}_lb.x ? 1.0f : 0.0f, {0}_la.y > {0}_lb.y ? 1.0f : 0.0f, {0}_la.z > {0}_lb.z ? 1.0f : 0.0f, {0}_la.w > {0}_lb.w ? 1.0f : 0.0f)", sid);
                        break;
                    }
                    case MathNode::Op::Modulo: {
                        // Blender floored modulo (not fmod): a - b*floor(a/b).
                        const std::string b = twoOp("float4(1.0f,1.0f,1.0f,1.0f)");
                        block += shaderFmt("    float4 {0}_la = {1};\n", sid, a);
                        block += shaderFmt("    float4 {0}_lb = max(({1}), float4(1e-5f,1e-5f,1e-5f,1e-5f));\n", sid, b);
                        expr = shaderFmt("({0}_la - {0}_lb * floor({0}_la / {0}_lb))", sid);
                        break;
                    }
                    case MathNode::Op::Absolute:
                        expr = shaderFmt("(abs({0}))", a);
                        break;
                    case MathNode::Op::Floor:
                        expr = shaderFmt("(floor({0}))", a);
                        break;
                    case MathNode::Op::Ceil:
                        expr = shaderFmt("(ceil({0}))", a);
                        break;
                    case MathNode::Op::Fract:
                        expr = shaderFmt("(frac({0}))", a);
                        break;
                }
                if (typedInputInvalid) {
                    return fail("typed Math input is invalid");
                }
                if (clampResult) {
                    expr = shaderFmt("saturate({0})", expr);
                }
                block += shaderFmt("    float4 {0}_Value = {1};\n", sid, expr);
            } else if (const auto* n = dynamic_cast<const PrincipledBSDFNode*>(node)) {
                const std::string base = resolver.valueExpr(
                    node, "BaseColor", PinType::Vector4,
                    "float4(0.8f,0.8f,0.8f,1.0f)");
                const std::string metal = resolver.valueExpr(
                    node, "Metallic", PinType::Float, "0.0f");
                const std::string rough = resolver.valueExpr(
                    node, "Roughness", PinType::Float, "0.5f");
                const std::string specular = resolver.valueExpr(
                    node, "Specular", PinType::Float, "PrincipledFactors.x");
                const std::string ior = resolver.valueExpr(
                    node, "IOR", PinType::Float, "PrincipledFactors.y");
                const std::string transmission = resolver.valueExpr(
                    node, "Transmission", PinType::Float, "PrincipledFactors.z");
                const std::string thinWall = resolver.valueExpr(
                    node, "ThinWall", PinType::Float, "TransmissionMode.x");
                const std::string coat = resolver.valueExpr(
                    node, "Coat", PinType::Float, "ClearcoatFactors.x");
                const std::string coatRoughness = resolver.valueExpr(
                    node, "CoatRoughness", PinType::Float, "ClearcoatFactors.y");
                const std::string coatIor = resolver.valueExpr(
                    node, "CoatIOR", PinType::Float, "ClearcoatFactors.z");
                const std::string coatTint = resolver.valueExpr(
                    node, "CoatTint", PinType::Vector4,
                    "float4(ClearcoatTintFactors.rgb,1.0f)");
                const std::string coatNormalStrength = resolver.valueExpr(
                    node, "CoatNormalStrength", PinType::Float,
                    "ClearcoatTintFactors.w");
                const std::string sheen = resolver.valueExpr(
                    node, "Sheen", PinType::Float, "PrincipledFactors.w");
                const std::string sheenRoughness = resolver.valueExpr(
                    node, "SheenRoughness", PinType::Float, "SheenFactors.x");
                const std::string sheenTint = resolver.valueExpr(
                    node, "SheenTint", PinType::Vector4,
                    "float4(SheenFactors.yzw,1.0f)");
                const std::string subsurface = resolver.valueExpr(
                    node, "Subsurface", PinType::Float, "SubsurfaceFactors.x");
                const std::string subsurfaceColor = resolver.valueExpr(
                    node, "SubsurfaceColor", PinType::Vector4,
                    "float4(SubsurfaceFactors.yzw,1.0f)");
                const std::string subsurfaceRadius = resolver.valueExpr(
                    node, "SubsurfaceRadius", PinType::Vector3,
                    "SubsurfaceRadius.rgb");
                const std::string subsurfaceRoughness = resolver.valueExpr(
                    node, "SubsurfaceRoughness", PinType::Float,
                    "SubsurfaceScatteringFactors.y");
                const std::string subsurfaceIor = resolver.valueExpr(
                    node, "SubsurfaceIOR", PinType::Float, "SubsurfaceRadius.w");
                const std::string subsurfaceAnisotropy = resolver.valueExpr(
                    node, "SubsurfaceAnisotropy", PinType::Float,
                    "SubsurfaceScatteringFactors.x");
                const std::string specularTint = resolver.valueExpr(
                    node, "SpecularTint", PinType::Vector4,
                    "float4(SpecularTintFactors.rgb,1.0f)");
                const std::string thinFilmThickness = resolver.valueExpr(
                    node, "ThinFilmThickness", PinType::Float, "ThinFilmFactors.x");
                const std::string thinFilmIor = resolver.valueExpr(
                    node, "ThinFilmIOR", PinType::Float, "ThinFilmFactors.y");
                const std::string anisotropy = resolver.valueExpr(
                    node, "Anisotropy", PinType::Float, "AnisotropyFactors.x");
                const std::string anisotropyRotation = resolver.valueExpr(
                    node, "AnisotropyRotation", PinType::Float,
                    "AnisotropyFactors.y");
                const std::string emis = resolver.valueExpr(
                    node, "EmissionColor", PinType::Vector4,
                    "float4(0.0f,0.0f,0.0f,1.0f)");
                const std::string emisStrength = resolver.valueExpr(
                    node, "EmissionStrength", PinType::Float, "1.0f");
                const std::string alpha = resolver.valueExpr(
                    node, "Alpha", PinType::Float, "1.0f");
                // Unconnected Normal/Occlusion fall back to the sampled
                // values so a graph without normal work behaves like the
                // fixed path instead of flattening the normal map.
                const std::string normal = resolver.valueExpr(
                    node, "Normal", PinType::Vector3, "normalSample");
                const std::string occ = resolver.valueExpr(
                    node, "Occlusion", PinType::Float, "occlusionSample");
                block += shaderFmt("    float4 {0}_baseColor = {1};\n", sid, base);
                block += shaderFmt("    float {0}_metallic = saturate({1});\n", sid, metal);
                block += shaderFmt("    float {0}_roughness = saturate({1});\n", sid, rough);
                block += shaderFmt("    float {0}_specular = saturate({1});\n", sid, specular);
                block += shaderFmt("    float {0}_ior = clamp({1}, 1.0f, 3.0f);\n", sid, ior);
                block += shaderFmt("    float {0}_transmission = saturate({1});\n", sid, transmission);
                block += shaderFmt("    float {0}_thinWall = saturate({1});\n", sid, thinWall);
                block += shaderFmt("    float {0}_coat = saturate({1});\n", sid, coat);
                block += shaderFmt("    float {0}_coatRoughness = saturate({1});\n", sid, coatRoughness);
                block += shaderFmt("    float {0}_coatIor = clamp({1}, 1.0f, 2.0f);\n", sid, coatIor);
                block += shaderFmt("    float4 {0}_coatTint = {1};\n", sid, coatTint);
                block += shaderFmt("    float {0}_coatNormalStrength = saturate({1});\n", sid, coatNormalStrength);
                block += shaderFmt("    float {0}_sheen = saturate({1});\n", sid, sheen);
                block += shaderFmt("    float {0}_sheenRoughness = saturate({1});\n", sid, sheenRoughness);
                block += shaderFmt("    float4 {0}_sheenTint = {1};\n", sid, sheenTint);
                block += shaderFmt("    float {0}_subsurface = saturate({1});\n", sid, subsurface);
                block += shaderFmt("    float4 {0}_subsurfaceColor = {1};\n", sid, subsurfaceColor);
                block += shaderFmt("    float3 {0}_subsurfaceRadius = max({1}, float3(0.0f,0.0f,0.0f));\n", sid, subsurfaceRadius);
                block += shaderFmt("    float {0}_subsurfaceRoughness = saturate({1});\n", sid, subsurfaceRoughness);
                block += shaderFmt("    float {0}_subsurfaceIor = clamp({1}, 1.0f, 2.0f);\n", sid, subsurfaceIor);
                block += shaderFmt("    float {0}_subsurfaceAnisotropy = clamp({1}, -0.9f, 0.9f);\n", sid, subsurfaceAnisotropy);
                block += shaderFmt("    float4 {0}_specularTint = {1};\n", sid, specularTint);
                block += shaderFmt("    float {0}_thinFilmThickness = clamp({1}, 0.0f, 1000.0f);\n", sid, thinFilmThickness);
                block += shaderFmt("    float {0}_thinFilmIor = clamp({1}, 1.0f, 2.5f);\n", sid, thinFilmIor);
                block += shaderFmt("    float {0}_anisotropy = clamp({1}, -1.0f, 1.0f);\n", sid, anisotropy);
                block += shaderFmt("    float {0}_anisotropyRotation = {1};\n", sid, anisotropyRotation);
                block += shaderFmt("    float3 {0}_emission = ({1}).rgb * max({2}, 0.0f);\n",
                                     sid, emis, emisStrength);
                block += shaderFmt("    float {0}_alpha = saturate({1});\n", sid, alpha);
                block += shaderFmt("    float3 {0}_normal = {1};\n", sid, normal);
                block += shaderFmt("    float {0}_occlusion = saturate({1});\n", sid, occ);
            } else if (dynamic_cast<const DiffuseBSDFNode*>(node)) {
                const std::string color = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.8f,0.8f,0.8f,1.0f)");
                const std::string roughness = resolver.valueExpr(
                    node, "Roughness", PinType::Float, "0.0f");
                const std::string normal = resolver.valueExpr(
                    node, "Normal", PinType::Vector3, "normalSample");
                block += shaderFmt("    float4 {0}_Color = {1};\n", sid, color);
                block += shaderFmt("    float {0}_Roughness = saturate({1});\n",
                                     sid, roughness);
                block += shaderFmt("    float3 {0}_Normal = {1};\n", sid, normal);
            } else if (dynamic_cast<const GlossyBSDFNode*>(node)) {
                const std::string color = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(0.8f,0.8f,0.8f,1.0f)");
                const std::string roughness = resolver.valueExpr(
                    node, "Roughness", PinType::Float, "0.5f");
                const std::string anisotropy = resolver.valueExpr(
                    node, "Anisotropy", PinType::Float, "0.0f");
                const std::string rotation = resolver.valueExpr(
                    node, "Rotation", PinType::Float, "0.0f");
                const std::string normal = resolver.valueExpr(
                    node, "Normal", PinType::Vector3, "normalSample");
                block += shaderFmt("    float4 {0}_Color = {1};\n", sid, color);
                block += shaderFmt("    float {0}_Roughness = saturate({1});\n",
                                     sid, roughness);
                block += shaderFmt("    float {0}_Anisotropy = clamp({1}, -1.0f, 1.0f);\n",
                                     sid, anisotropy);
                block += shaderFmt("    float {0}_Rotation = frac({1}) * 6.28318530718f;\n",
                                     sid, rotation);
                block += shaderFmt("    float3 {0}_Normal = {1};\n", sid, normal);
            } else if (dynamic_cast<const GlassBSDFNode*>(node)) {
                const std::string color = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(1.0f,1.0f,1.0f,1.0f)");
                const std::string roughness = resolver.valueExpr(
                    node, "Roughness", PinType::Float, "0.0f");
                const std::string ior = resolver.valueExpr(
                    node, "IOR", PinType::Float, "1.5f");
                const std::string normal = resolver.valueExpr(
                    node, "Normal", PinType::Vector3, "normalSample");
                block += shaderFmt("    float4 {0}_Color = {1};\n", sid, color);
                block += shaderFmt("    float {0}_Roughness = saturate({1});\n",
                                     sid, roughness);
                block += shaderFmt("    float {0}_IOR = clamp({1}, 1.0f, 3.0f);\n",
                                     sid, ior);
                block += shaderFmt("    float3 {0}_Normal = {1};\n", sid, normal);
            } else if (dynamic_cast<const EmissionNode*>(node)) {
                const std::string color = resolver.valueExpr(
                    node, "Color", PinType::Vector4,
                    "float4(1.0f,1.0f,1.0f,1.0f)");
                const std::string strength = resolver.valueExpr(
                    node, "Strength", PinType::Float, "1.0f");
                const std::string emission = shaderFmt(
                    "(({0}).rgb * max(({1}), 0.0f))", color, strength);
                block += shaderFmt("    float4 {0}_baseColor = float4(0.0f,0.0f,0.0f,1.0f);\n", sid);
                block += shaderFmt("    float {0}_metallic = 0.0f;\n", sid);
                block += shaderFmt("    float {0}_roughness = 1.0f;\n", sid);
                block += shaderFmt("    float3 {0}_emission = {1};\n", sid, emission);
                block += shaderFmt("    float {0}_alpha = 1.0f;\n", sid);
                block += shaderFmt("    float3 {0}_normal = normalSample;\n", sid);
                block += shaderFmt("    float {0}_occlusion = 1.0f;\n", sid);
                block += shaderFmt("    float3 {0}_closureEmission = {1};\n", sid, emission);
            } else if (dynamic_cast<const MixShaderNode*>(node)) {
                const std::string f = resolver.valueExpr(
                    node, "Fac", PinType::Float, "0.5f");
                block += shaderFmt("    float {0}_fac = saturate({1});\n", sid, f);
            } else if (dynamic_cast<const HoldoutNode*>(node)) {
                // The zero-alpha closure is selected by the Material Output
                // evaluator below; this node has no value-expression inputs.
            } else if (dynamic_cast<const MaterialOutputNode*>(node)) {
                const MaterialGraphSurfaceProgram& surfaceProgram =
                    result.surfaceProgram;
                const MaterialGraphSurfaceNode& rootSurfaceNode =
                    surfaceProgram.nodes[
                        surfaceProgram.output.surfaceNodeIndex];
                if (rootSurfaceNode.kind ==
                    MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                    block += shaderFmt("    {0} = 1.0f;\n",
                                         defaultWeightVariable);
                } else {
                    block += shaderFmt("    {0} += 1.0f;\n",
                        "artGraphWeight_" +
                            sanitizeShaderId(rootSurfaceNode.nodeId));
                }
                const auto emitBranchWeight = [&](unsigned int branchIndex,
                                                  bool branchB,
                                                  const std::string& mixId,
                                                  const std::string& parentWeight) {
                    const MaterialGraphSurfaceNode& branchNode =
                        surfaceProgram.nodes[branchIndex];
                    const std::string targetWeight =
                        branchNode.kind ==
                                MaterialGraphSurfaceNodeKind::DefaultPrincipled
                            ? defaultWeightVariable
                            : "artGraphWeight_" +
                                  sanitizeShaderId(branchNode.nodeId);
                    if (branchB) {
                        block += shaderFmt(
                            "    {0} += {1} * {2}_fac;\n",
                            targetWeight, parentWeight, mixId);
                    } else {
                        block += shaderFmt(
                            "    {0} += {1} * (1.0f - {2}_fac);\n",
                            targetWeight, parentWeight, mixId);
                    }
                };
                for (std::size_t index = surfaceProgram.nodes.size();
                     index > 0u; --index) {
                    const MaterialGraphSurfaceNode& mixNode =
                        surfaceProgram.nodes[index - 1u];
                    if (mixNode.kind != MaterialGraphSurfaceNodeKind::Mix) {
                        continue;
                    }
                    const std::string mixId =
                        sanitizeShaderId(mixNode.nodeId);
                    const std::string parentWeight =
                        "artGraphWeight_" + mixId;
                    emitBranchWeight(mixNode.branchAIndex, false, mixId,
                                     parentWeight);
                    emitBranchWeight(mixNode.branchBIndex, true, mixId,
                                     parentWeight);
                }
                block += "    float4 graphBaseColor = float4(0.8f,0.8f,0.8f,1.0f);\n";
                block += "    float graphMetallic = 0.0f;\n";
                block += "    float graphRoughness = 0.5f;\n";
                block += "    float3 graphEmission = float3(0.0f,0.0f,0.0f);\n";
                block += "    float graphAlpha = 1.0f;\n";
                block += "    float3 graphNormalSample = normalSample;\n";
                block += "    float graphOcclusion = occlusionSample;\n";
                block += "    float graphPbrWeight = 1.0f;\n";
                block += "    float3 graphClosureEmission = float3(0.0f,0.0f,0.0f);\n";
                // PinType records vector width, not coordinate space. Preserve
                // proven world-space sources through a Separate/Combine round-trip.
                enum class GraphVectorSpace {
                    Unknown,
                    World
                };
                const auto graphVectorSpaceForOutput =
                    [&resolver](const auto& self, const Pin* outputPin)
                    -> GraphVectorSpace {
                    if (!outputPin || !outputPin->owner ||
                        outputPin->type != PinType::Vector3) {
                        return GraphVectorSpace::Unknown;
                    }
                    const ShaderNodeBase* sourceNode = outputPin->owner;
                    if (dynamic_cast<const GeometryNode*>(sourceNode) ||
                        dynamic_cast<const BumpNode*>(sourceNode) ||
                        dynamic_cast<const NormalMapNode*>(sourceNode)) {
                        return GraphVectorSpace::World;
                    }
                    if (dynamic_cast<const CombineXYZNode*>(sourceNode) &&
                        outputPin->name == "Vector") {
                        for (const char* component : {"X", "Y", "Z"}) {
                            const auto scalarSource =
                                resolver.sourceFor(sourceNode, component);
                            const auto* separate =
                                dynamic_cast<const SeparateXYZNode*>(
                                    scalarSource.first);
                            if (!separate || !scalarSource.second) {
                                return GraphVectorSpace::Unknown;
                            }
                            const auto vectorSource =
                                resolver.sourceFor(separate, "Vector");
                            if (!vectorSource.second ||
                                self(self, vectorSource.second) !=
                                    GraphVectorSpace::World) {
                                return GraphVectorSpace::Unknown;
                            }
                        }
                        return GraphVectorSpace::World;
                    }
                    return GraphVectorSpace::Unknown;
                };
                const auto appendGraphNormalBinding =
                    [&block, &resolver,
                     &graphVectorSpaceForOutput](const ShaderNodeBase* bsdf) {
                        const auto normalSource =
                            resolver.sourceFor(bsdf, "Normal");
                        if (!normalSource.first || !normalSource.second) {
                            return;
                        }
                        const auto* normalMap =
                            dynamic_cast<const NormalMapNode*>(
                                normalSource.first);
                        if (normalMap &&
                            normalMap->space ==
                                NormalMapNode::Space::Tangent) {
                            const std::string normalMapId =
                                sanitizeShaderId(normalSource.first->id);
                            block += shaderFmt(
                                "        graphNormalSample = {0}_TangentEncoded;\n",
                                normalMapId);
                            block +=
                                "        graphNormalMapEnabled = 1.0f;\n";
                            const auto normalUvSource =
                                resolver.sourceFor(bsdf, "Normal UV");
                            if (normalUvSource.first &&
                                normalUvSource.second) {
                                block += shaderFmt(
                                    "        graphNormalMapUv = {0};\n",
                                    resolver.valueExpr(
                                        bsdf, "Normal UV", PinType::Vector2,
                                        "normalMapUv"));
                            } else {
                                block += shaderFmt(
                                    "        graphNormalMapUv = {0}_normalUv;\n",
                                    normalMapId);
                            }
                            return;
                        }
                        const auto normalUvSource =
                            resolver.sourceFor(bsdf, "Normal UV");
                        const bool hasKnownWorldSpace =
                            graphVectorSpaceForOutput(
                                graphVectorSpaceForOutput,
                                normalSource.second) == GraphVectorSpace::World;
                        if (hasKnownWorldSpace ||
                            !normalUvSource.first ||
                            !normalUvSource.second) {
                            const std::string worldNormal =
                                sanitizeShaderId(normalSource.first->id) +
                                "_" + normalSource.second->name;
                            block += shaderFmt(
                                "        graphWorldNormal = normalize({0});\n",
                                worldNormal);
                            block +=
                                "        graphUseWorldNormal = 1.0f;\n";
                            return;
                        }
                        block +=
                            "        graphNormalMapEnabled = 1.0f;\n";
                        block += shaderFmt(
                            "        graphNormalMapUv = {0};\n",
                            resolver.valueExpr(
                                bsdf, "Normal UV", PinType::Vector2,
                                "normalMapUv"));
                    };
                for (std::size_t closureIndex = 0;
                     closureIndex < surfaceClosures.size(); ++closureIndex) {
                    const SurfaceClosure& closure = surfaceClosures[closureIndex];
                    block += shaderFmt(
                        "    if (graphClosureIndex == {0}u) {{\n",
                        closureIndex);
                    if (const auto* principled =
                            dynamic_cast<const PrincipledBSDFNode*>(closure.node)) {
                        const std::string pbr = sanitizeShaderId(principled->id);
                        block += shaderFmt("        graphBaseColor = {0}_baseColor;\n", pbr);
                        block += shaderFmt("        graphMetallic = {0}_metallic;\n", pbr);
                        block += shaderFmt("        graphRoughness = {0}_roughness;\n", pbr);
                        block += shaderFmt("        graphEmission = {0}_emission;\n", pbr);
                        block += shaderFmt("        graphAlpha = {0}_alpha;\n", pbr);
                        block += shaderFmt("        graphNormalSample = {0}_normal;\n", pbr);
                        appendGraphNormalBinding(principled);
                        block += shaderFmt("        graphOcclusion = {0}_occlusion;\n", pbr);
                        block += shaderFmt(
                            "        graphPrincipledFactors = float4({0}_specular, {0}_ior, {0}_transmission, {0}_sheen);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphTransmissionMode.x = {0}_thinWall;\n",
                            pbr);
                        block += shaderFmt(
                            "        graphClearcoatFactors = float4({0}_coat, {0}_coatRoughness, {0}_coatIor, ClearcoatFactors.w);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphClearcoatTintFactors = float4({0}_coatTint.rgb, {0}_coatNormalStrength);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphSheenFactors = float4({0}_sheenRoughness, {0}_sheenTint.rgb);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphSubsurfaceFactors = float4({0}_subsurface, {0}_subsurfaceColor.rgb);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphSubsurfaceRadius = float4({0}_subsurfaceRadius, {0}_subsurfaceIor);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphSubsurfaceScatteringFactors.y = {0}_subsurfaceRoughness;\n",
                            pbr);
                        block += shaderFmt(
                            "        graphSubsurfaceScatteringFactors.x = {0}_subsurfaceAnisotropy;\n",
                            pbr);
                        block += shaderFmt(
                            "        graphSpecularTintFactors.rgb = {0}_specularTint.rgb;\n",
                            pbr);
                        block += shaderFmt(
                            "        graphThinFilmFactors.xy = float2({0}_thinFilmThickness, {0}_thinFilmIor);\n",
                            pbr);
                        block += shaderFmt(
                            "        graphAnisotropyFactors.xy = float2({0}_anisotropy, {0}_anisotropyRotation);\n",
                            pbr);
                        block += "        graphPbrWeight = 1.0f;\n";
                    } else if (const auto* diffuse =
                                   dynamic_cast<const DiffuseBSDFNode*>(closure.node)) {
                        const std::string diffuseId = sanitizeShaderId(diffuse->id);
                        block += shaderFmt(
                            "        graphBaseColor = float4({0}_Color.rgb, 1.0f);\n",
                            diffuseId);
                        block += "        graphMetallic = 0.0f;\n";
                        block += "        graphRoughness = 0.04f;\n";
                        block += "        graphEmission = float3(0.0f,0.0f,0.0f);\n";
                        block += "        graphAlpha = 1.0f;\n";
                        block += shaderFmt(
                            "        graphNormalSample = {0}_Normal;\n", diffuseId);
                        appendGraphNormalBinding(diffuse);
                        block += "        graphOcclusion = 1.0f;\n";
                        block += "        graphPrincipledFactors = float4(0.0f,1.0f,0.0f,0.0f);\n";
                        block += "        graphTransmissionMode.x = 0.0f;\n";
                        block += "        graphClearcoatFactors = float4(0.0f,0.0f,1.0f,0.0f);\n";
                        block += "        graphClearcoatTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphSheenFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSubsurfaceFactors = float4(0.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceRadius = float4(1.0f,1.0f,1.0f,1.0f);\n";
                        block += shaderFmt(
                            "        graphSubsurfaceScatteringFactors = float4(0.0f,{0}_Roughness,0.0f,0.0f);\n",
                            diffuseId);
                        block += "        graphSpecularTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphThinFilmFactors = float4(0.0f,1.0f,0.0f,0.0f);\n";
                        block += "        graphAnisotropyFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphDiffuseOnly = true;\n";
                        block += "        graphPbrWeight = 1.0f;\n";
                    } else if (const auto* glossy =
                                   dynamic_cast<const GlossyBSDFNode*>(closure.node)) {
                        const std::string glossyId = sanitizeShaderId(glossy->id);
                        block += shaderFmt(
                            "        graphBaseColor = float4({0}_Color.rgb, 1.0f);\n",
                            glossyId);
                        block += "        graphMetallic = 1.0f;\n";
                        block += shaderFmt(
                            "        graphRoughness = {0}_Roughness;\n", glossyId);
                        block += "        graphEmission = float3(0.0f,0.0f,0.0f);\n";
                        block += "        graphAlpha = 1.0f;\n";
                        block += shaderFmt(
                            "        graphNormalSample = {0}_Normal;\n", glossyId);
                        appendGraphNormalBinding(glossy);
                        block += "        graphOcclusion = 1.0f;\n";
                        block += "        graphPrincipledFactors = float4(0.5f,1.5f,0.0f,0.0f);\n";
                        block += "        graphTransmissionMode = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphClearcoatFactors = float4(0.0f,0.0f,1.0f,0.0f);\n";
                        block += "        graphClearcoatTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphSheenFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSubsurfaceFactors = float4(0.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceRadius = float4(1.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceScatteringFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSpecularTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphThinFilmFactors = float4(0.0f,1.0f,0.0f,0.0f);\n";
                        block += shaderFmt(
                            "        graphAnisotropyFactors = float4({0}_Anisotropy,{0}_Rotation,0.0f,0.0f);\n",
                            glossyId);
                        block += "        graphDiffuseOnly = false;\n";
                        block += "        graphGlossyOnly = true;\n";
                        block += "        graphPbrWeight = 1.0f;\n";
                    } else if (const auto* glass =
                                   dynamic_cast<const GlassBSDFNode*>(closure.node)) {
                        const std::string glassId = sanitizeShaderId(glass->id);
                        block += shaderFmt(
                            "        graphBaseColor = float4({0}_Color.rgb, 1.0f);\n",
                            glassId);
                        block += "        graphMetallic = 0.0f;\n";
                        block += shaderFmt(
                            "        graphRoughness = {0}_Roughness;\n", glassId);
                        block += "        graphEmission = float3(0.0f,0.0f,0.0f);\n";
                        block += "        graphAlpha = 1.0f;\n";
                        block += shaderFmt(
                            "        graphNormalSample = {0}_Normal;\n", glassId);
                        appendGraphNormalBinding(glass);
                        block += "        graphOcclusion = 1.0f;\n";
                        block += shaderFmt(
                            "        graphPrincipledFactors = float4(0.5f,{0}_IOR,1.0f,0.0f);\n",
                            glassId);
                        block += "        graphTransmissionMode = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphClearcoatFactors = float4(0.0f,0.0f,1.0f,0.0f);\n";
                        block += "        graphClearcoatTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphSheenFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSubsurfaceFactors = float4(0.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceRadius = float4(1.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceScatteringFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSpecularTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphThinFilmFactors = float4(0.0f,1.0f,0.0f,0.0f);\n";
                        block += "        graphAnisotropyFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphDiffuseOnly = false;\n";
                        block += "        graphGlossyOnly = false;\n";
                        block += "        graphPbrWeight = 1.0f;\n";
                    } else if (dynamic_cast<const HoldoutNode*>(closure.node)) {
                        block += "        graphBaseColor = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphMetallic = 0.0f;\n";
                        block += "        graphRoughness = 1.0f;\n";
                        block += "        graphEmission = float3(0.0f,0.0f,0.0f);\n";
                        block += "        graphAlpha = 0.0f;\n";
                        block += "        graphNormalSample = normalSample;\n";
                        block += "        graphOcclusion = 1.0f;\n";
                        block += "        graphPrincipledFactors = float4(0.0f,1.0f,0.0f,0.0f);\n";
                        block += "        graphTransmissionMode = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphClearcoatFactors = float4(0.0f,0.0f,1.0f,0.0f);\n";
                        block += "        graphClearcoatTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphSheenFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSubsurfaceFactors = float4(0.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceRadius = float4(1.0f,1.0f,1.0f,1.0f);\n";
                        block += "        graphSubsurfaceScatteringFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphSpecularTintFactors = float4(1.0f,1.0f,1.0f,0.0f);\n";
                        block += "        graphThinFilmFactors = float4(0.0f,1.0f,0.0f,0.0f);\n";
                        block += "        graphAnisotropyFactors = float4(0.0f,0.0f,0.0f,0.0f);\n";
                        block += "        graphDiffuseOnly = false;\n";
                        block += "        graphGlossyOnly = false;\n";
                        block += "        graphPbrWeight = 0.0f;\n";
                    } else if (const auto* emission =
                                   dynamic_cast<const EmissionNode*>(closure.node)) {
                        const std::string emissionId =
                            sanitizeShaderId(emission->id);
                        block += "        graphBaseColor = float4(0.0f,0.0f,0.0f,1.0f);\n";
                        block += "        graphMetallic = 0.0f;\n";
                        block += "        graphRoughness = 1.0f;\n";
                        block += "        graphEmission = float3(0.0f,0.0f,0.0f);\n";
                        block += "        graphAlpha = 1.0f;\n";
                        block += "        graphNormalSample = normalSample;\n";
                        block += "        graphOcclusion = 1.0f;\n";
                        block += "        graphPbrWeight = 0.0f;\n";
                        block += shaderFmt(
                            "        graphClosureEmission = {0}_closureEmission;\n",
                            emissionId);
                    } else {
                        block += "        graphBaseColor = float4(0.8f,0.8f,0.8f,1.0f);\n";
                        block += "        graphMetallic = 0.0f;\n";
                        block += "        graphRoughness = 0.5f;\n";
                        block += "        graphEmission = float3(0.0f,0.0f,0.0f);\n";
                        block += "        graphAlpha = 1.0f;\n";
                        block += "        graphNormalSample = normalSample;\n";
                        block += "        graphOcclusion = occlusionSample;\n";
                        block += "        graphPbrWeight = 1.0f;\n";
                    }
                    block += shaderFmt("        closureWeight = {0};\n",
                                         closure.weightVariable);
                    block += "    }\n";
                }
                // Blender Displacement: world-space normal from a Bump node.
                // Unconnected (or non-vector) links leave the flag at 0.
                {
                    PinType dispFrom = PinType::Vector3;
                    const auto dispSrc = resolver.sourceFor(node, "Displacement", &dispFrom);
                    if (dispSrc.first && dispSrc.second &&
                        (dispFrom == PinType::Vector2 || dispFrom == PinType::Vector3 ||
                         dispFrom == PinType::Vector4 || dispFrom == PinType::Float)) {
                        const std::string v = sanitizeShaderId(dispSrc.first->id) + "_" +
                                              dispSrc.second->name;
                        const std::string disp = matConvert(v, dispFrom, PinType::Vector3,
                                                            "normalize(In.WorldNormal)");
                        block += shaderFmt("    graphWorldNormal = normalize({0});\n", disp);
                        block += "    graphUseWorldNormal = 1.0f;\n";
                    }
                }
            } else if (dynamic_cast<const ColorNode*>(node) ||
                       dynamic_cast<const AddNode*>(node) ||
                       dynamic_cast<const OutputNode*>(node)) {
                return fail(std::string("unsupported node in material graph: ") + node->name);
            } else {
                return fail(std::string("unknown node in material graph: ") + node->name);
            }
        }

        result.ok = true;
        if (outputCount > 1u && result.error.empty()) {
            result.error = "warning: multiple Material Output nodes, using first";
        }
        for (unsigned int index = 0;
             index < result.textureResourceCount; ++index) {
            result.helperHlsl += shaderFmt(
                "Texture2D g_MaterialGraphTexture{0} : register(t{1});\n",
                index, MaterialGraphTextureRegisterBase + index);
        }
        matEmitProceduralHelpers(result.helperHlsl);
        result.blockHlsl = std::move(block);
        uint64_t h = 14695981039346656037ULL;
        for (unsigned char c : result.helperHlsl) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        for (unsigned char c : result.blockHlsl) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        result.hashHex = shaderFmt("{:016x}", h);
        return result;
    }

    MaterialGraphProgramDecodeResult decodeMaterialGraphProgramJson(
        const std::string& json) {
        MaterialGraphProgramDecodeResult result;
        const auto fail = [&result](const char* message) {
            result.ok = false;
            result.error = message;
            return false;
        };
        const QByteArray bytes(json.data(), static_cast<qsizetype>(json.size()));
        QJsonParseError parseError{};
        const QJsonDocument document =
            QJsonDocument::fromJson(bytes, &parseError);
        if (parseError.error != QJsonParseError::NoError ||
            !document.isObject()) {
            fail("typed material program is not a valid JSON object");
            return result;
        }
        const QJsonObject root = document.object();
        const auto parseSchemaVersion = [](const QJsonValue& value) {
            if (!value.isDouble()) {
                return -1;
            }
            const double number = value.toDouble(
                std::numeric_limits<double>::quiet_NaN());
            if (!std::isfinite(number) || number < 0.0 ||
                number > static_cast<double>(std::numeric_limits<int>::max()) ||
                std::floor(number) != number) {
                return -1;
            }
            return static_cast<int>(number);
        };
        const int typedSchemaVersion = parseSchemaVersion(
            root.value(QStringLiteral("schemaVersion")));
        if (root.value(QStringLiteral("schemaId")).toString() !=
                QStringLiteral("artifact.material-program") ||
            (typedSchemaVersion != 1 && typedSchemaVersion != 2 &&
             typedSchemaVersion != 3 &&
             typedSchemaVersion != static_cast<int>(
                 MaterialGraphProgramSchemaVersion))) {
            fail("unsupported typed material program schema");
            return result;
        }
        result.valueProgram.schemaVersion =
            typedSchemaVersion >= static_cast<int>(
                MaterialGraphValueProgramSchemaVersion)
                ? MaterialGraphValueProgramSchemaVersion
                : static_cast<unsigned int>(typedSchemaVersion);
        result.surfaceProgram.schemaVersion =
            static_cast<unsigned int>(typedSchemaVersion);

        const auto parsePinType = [](const QJsonValue& value, PinType& type) {
            if (!value.isString()) {
                return false;
            }
            const QString name = value.toString();
            if (name == QStringLiteral("Float")) type = PinType::Float;
            else if (name == QStringLiteral("Vector2")) type = PinType::Vector2;
            else if (name == QStringLiteral("Vector3")) type = PinType::Vector3;
            else if (name == QStringLiteral("Vector4")) type = PinType::Vector4;
            else if (name == QStringLiteral("Texture2D")) type = PinType::Texture2D;
            else if (name == QStringLiteral("Shader")) type = PinType::Shader;
            else return false;
            return true;
        };
        const auto parseUnsignedIndex = [](const QJsonValue& value,
                                           unsigned int& index) {
            if (!value.isDouble()) {
                return false;
            }
            const double number = value.toDouble();
            if (!std::isfinite(number) || number < 0.0 ||
                number > static_cast<double>(
                    std::numeric_limits<unsigned int>::max()) ||
                std::floor(number) != number) {
                return false;
            }
            index = static_cast<unsigned int>(number);
            return true;
        };
        const auto parseParameters = [&](const QJsonValue& value,
                                         auto& destination,
                                         QJsonObject& decodedObject) {
            if (!value.isArray()) {
                return fail("typed node parameters must be an array");
            }
            const QJsonArray entries = value.toArray();
            destination.reserve(static_cast<std::size_t>(entries.size()));
            ArtifactCore::ArtifactHashMap<std::string, std::size_t> uniquePaths;
            uniquePaths.reserve(static_cast<std::size_t>(entries.size()));
            for (const QJsonValue& entryValue : entries) {
                if (!entryValue.isObject()) {
                    return fail("typed node parameter entry must be an object");
                }
                const QJsonObject entry = entryValue.toObject();
                const QJsonValue pathValue = entry.value(QStringLiteral("path"));
                const QJsonValue kindValue = entry.value(QStringLiteral("kind"));
                if (!pathValue.isString() || !kindValue.isString()) {
                    return fail("typed node parameter path or kind is missing");
                }
                MaterialGraphValueParameter parameter;
                parameter.path = pathValue.toString().toStdString();
                if (parameter.path.empty() || parameter.path.front() != '/') {
                    return fail("typed node parameter path is not a JSON Pointer");
                }
                for (std::size_t offset = 0; offset < parameter.path.size(); ++offset) {
                    if (parameter.path[offset] == '~') {
                        if (offset + 1u >= parameter.path.size() ||
                            (parameter.path[offset + 1u] != '0' &&
                             parameter.path[offset + 1u] != '1')) {
                            return fail("typed node parameter path has an invalid escape");
                        }
                        ++offset;
                    }
                }
                const std::size_t parameterIndex = destination.size();
                if (!uniquePaths.tryEmplace(parameter.path,
                                            parameterIndex).second) {
                    return fail("typed node has duplicate parameter paths");
                }
                const QString kind = kindValue.toString();
                const QJsonValue parameterValue =
                    entry.value(QStringLiteral("value"));
                if (kind == QStringLiteral("null")) {
                    parameter.kind = MaterialGraphValueParameterKind::Null;
                    if (!parameterValue.isUndefined()) {
                        return fail("null parameter must not carry a value");
                    }
                } else if (kind == QStringLiteral("boolean")) {
                    parameter.kind = MaterialGraphValueParameterKind::Boolean;
                    if (!parameterValue.isBool()) {
                        return fail("boolean parameter has an invalid value");
                    }
                    parameter.booleanValue = parameterValue.toBool();
                } else if (kind == QStringLiteral("number")) {
                    parameter.kind = MaterialGraphValueParameterKind::Number;
                    if (!parameterValue.isDouble() ||
                        !std::isfinite(parameterValue.toDouble())) {
                        return fail("numeric parameter has an invalid value");
                    }
                    parameter.numberValue = parameterValue.toDouble();
                } else if (kind == QStringLiteral("string")) {
                    parameter.kind = MaterialGraphValueParameterKind::String;
                    if (!parameterValue.isString()) {
                        return fail("string parameter has an invalid value");
                    }
                    parameter.stringValue =
                        parameterValue.toString().toStdString();
                } else if (kind == QStringLiteral("object")) {
                    parameter.kind = MaterialGraphValueParameterKind::Object;
                    if (!parameterValue.isUndefined()) {
                        return fail("object parameter marker must not carry a value");
                    }
                } else if (kind == QStringLiteral("array")) {
                    parameter.kind = MaterialGraphValueParameterKind::Array;
                    if (!parameterValue.isUndefined()) {
                        return fail("array parameter marker must not carry a value");
                    }
                } else {
                    return fail("typed node parameter kind is unknown");
                }
                destination.append(std::move(parameter));
            }

            struct ArrayChildIndices {
                std::size_t count = 0u;
                std::size_t maximum = 0u;
            };
            ArtifactCore::ArtifactHashMap<std::string, ArrayChildIndices>
                arrayChildren;
            arrayChildren.reserve(static_cast<std::size_t>(entries.size()));
            const auto parseArrayIndex = [](std::string_view segment,
                                            std::size_t& index) {
                if (segment.empty() ||
                    (segment.size() > 1u && segment.front() == '0')) {
                    return false;
                }
                index = 0u;
                for (const char digit : segment) {
                    if (digit < '0' || digit > '9') {
                        return false;
                    }
                    const std::size_t value =
                        static_cast<std::size_t>(digit - '0');
                    if (index >
                        (std::numeric_limits<std::size_t>::max() - value) /
                            10u) {
                        return false;
                    }
                    index = index * 10u + value;
                }
                return true;
            };
            for (const MaterialGraphValueParameter& parameter : destination) {
                const std::size_t parentSeparator = parameter.path.rfind('/');
                if (parentSeparator == 0u) {
                    continue;
                }
                const std::string parentPath =
                    parameter.path.substr(0u, parentSeparator);
                const auto parentEntry = uniquePaths.find(parentPath);
                if (parentEntry == uniquePaths.end()) {
                    return fail("typed node parameter parent container is missing");
                }
                const MaterialGraphValueParameter& parent =
                    destination[parentEntry->second];
                if (parent.kind == MaterialGraphValueParameterKind::Object) {
                    continue;
                }
                if (parent.kind != MaterialGraphValueParameterKind::Array) {
                    return fail("typed node parameter parent is not a container");
                }

                const std::string_view arrayIndexText(
                    parameter.path.data() + parentSeparator + 1u,
                    parameter.path.size() - parentSeparator - 1u);
                std::size_t arrayIndex = 0u;
                if (!parseArrayIndex(arrayIndexText, arrayIndex)) {
                    return fail("typed node array parameter index is invalid");
                }
                auto [arrayEntry, inserted] = arrayChildren.tryEmplace(
                    parentPath, ArrayChildIndices{});
                (void)inserted;
                ++arrayEntry->second.count;
                arrayEntry->second.maximum = std::max(
                    arrayEntry->second.maximum, arrayIndex);
            }
            for (const MaterialGraphValueParameter& parameter : destination) {
                if (parameter.kind != MaterialGraphValueParameterKind::Array) {
                    continue;
                }
                const auto children = arrayChildren.find(parameter.path);
                if (children != arrayChildren.end() &&
                    children->second.maximum != children->second.count - 1u) {
                    return fail("typed node array parameter indices are not contiguous");
                }
            }

            const auto decodePointerSegment = [](std::string_view segment) {
                std::string decoded;
                decoded.reserve(segment.size());
                for (std::size_t index = 0u; index < segment.size(); ++index) {
                    if (segment[index] == '~') {
                        const char escaped = segment[++index];
                        decoded.push_back(escaped == '0' ? '~' : '/');
                    } else {
                        decoded.push_back(segment[index]);
                    }
                }
                return QString::fromStdString(decoded);
            };
            const auto directChildSegment = [](
                const std::string& parentPath,
                const std::string& childPath,
                std::string_view& segment) {
                if (childPath.size() <= parentPath.size() ||
                    childPath.compare(0u, parentPath.size(), parentPath) != 0 ||
                    childPath[parentPath.size()] != '/') {
                    return false;
                }
                segment = std::string_view(
                    childPath.data() + parentPath.size() + 1u,
                    childPath.size() - parentPath.size() - 1u);
                return segment.find('/') == std::string_view::npos;
            };
            const auto buildParameterValue = [&](auto&& self,
                                                 const std::string& path,
                                                 std::size_t depth,
                                                 QJsonValue& output) -> bool {
                if (depth > 64u) {
                    return fail("typed node parameter tree exceeds its depth limit");
                }
                const auto parameterEntry = uniquePaths.find(path);
                if (parameterEntry == uniquePaths.end()) {
                    return fail("typed node parameter tree references a missing path");
                }
                const MaterialGraphValueParameter& parameter =
                    destination[parameterEntry->second];
                switch (parameter.kind) {
                    case MaterialGraphValueParameterKind::Null:
                        output = QJsonValue(QJsonValue::Null);
                        return true;
                    case MaterialGraphValueParameterKind::Boolean:
                        output = QJsonValue(parameter.booleanValue);
                        return true;
                    case MaterialGraphValueParameterKind::Number:
                        output = QJsonValue(parameter.numberValue);
                        return true;
                    case MaterialGraphValueParameterKind::String:
                        output = QString::fromStdString(parameter.stringValue);
                        return true;
                    case MaterialGraphValueParameterKind::Object: {
                        QJsonObject object;
                        for (const MaterialGraphValueParameter& child : destination) {
                            std::string_view segment;
                            if (!directChildSegment(path, child.path, segment)) {
                                continue;
                            }
                            QJsonValue childValue;
                            if (!self(self, child.path, depth + 1u, childValue)) {
                                return false;
                            }
                            object.insert(decodePointerSegment(segment),
                                          childValue);
                        }
                        output = object;
                        return true;
                    }
                    case MaterialGraphValueParameterKind::Array: {
                        QJsonArray array;
                        const auto children = arrayChildren.find(path);
                        const std::size_t childCount =
                            children == arrayChildren.end()
                                ? 0u : children->second.count;
                        for (std::size_t index = 0u; index < childCount; ++index) {
                            const std::string childPath = path + "/" +
                                std::to_string(index);
                            QJsonValue childValue;
                            if (!self(self, childPath, depth + 1u, childValue)) {
                                return false;
                            }
                            array.append(childValue);
                        }
                        output = array;
                        return true;
                    }
                }
                return fail("typed node parameter kind cannot be reconstructed");
            };
            for (const MaterialGraphValueParameter& parameter : destination) {
                if (parameter.path.find('/', 1u) != std::string::npos) {
                    continue;
                }
                const std::string_view rootKey(parameter.path.data() + 1u,
                                               parameter.path.size() - 1u);
                QJsonValue rootValue;
                if (!buildParameterValue(buildParameterValue, parameter.path,
                                         1u, rootValue)) {
                    return false;
                }
                decodedObject.insert(decodePointerSegment(rootKey), rootValue);
            }
            return true;
        };
        const auto parseInput = [&](const QJsonValue& value,
                                    MaterialGraphSurfaceInput& input) {
            if (!value.isObject()) {
                return fail("typed socket input must be an object");
            }
            const QJsonObject inputObject = value.toObject();
            const QJsonValue socketIdValue =
                inputObject.value(QStringLiteral("socketId"));
            if (!socketIdValue.isString() || socketIdValue.toString().isEmpty() ||
                !parsePinType(inputObject.value(QStringLiteral("valueType")),
                              input.valueType) ||
                input.valueType == PinType::Shader) {
                return fail("typed socket input has an invalid ID or value type");
            }
            input.socketId = socketIdValue.toString().toStdString();
            if (typedSchemaVersion >= 2 &&
                (!matParseValueSemantic(
                     inputObject.value(QStringLiteral("semantic")),
                     input.semantic) ||
                 !matParseSemanticInputPolicy(
                     inputObject.value(QStringLiteral("semanticPolicy")),
                     input.semanticInputPolicy) ||
                 !matValueSemanticFitsType(input.semantic, input.valueType))) {
                return fail("typed socket semantic contract is invalid");
            }
            const QJsonValue operandValue =
                inputObject.value(QStringLiteral("operand"));
            if (!operandValue.isObject()) {
                return fail("typed socket input operand is missing");
            }
            const QJsonObject operandObject = operandValue.toObject();
            if (!parsePinType(operandObject.value(QStringLiteral("sourceType")),
                              input.operand.sourceType) ||
                input.operand.sourceType == PinType::Shader) {
                return fail("typed socket operand has an invalid source type");
            }
            const QString defaultPolicy = operandObject
                .value(QStringLiteral("defaultPolicy")).toString();
            if (defaultPolicy == QStringLiteral("nodeSemantic")) {
                input.operand.usesNodeSemanticDefault = true;
            } else if (defaultPolicy == QStringLiteral("socketValue")) {
                input.operand.usesNodeSemanticDefault = false;
            } else {
                return fail("typed socket operand has an unknown default policy");
            }
            const QJsonValue defaultValue =
                operandObject.value(QStringLiteral("defaultValue"));
            if (!defaultValue.isUndefined()) {
                if (!defaultValue.isArray() ||
                    defaultValue.toArray().size() != 4) {
                    return fail("typed socket default must have four lanes");
                }
                const QJsonArray lanes = defaultValue.toArray();
                const double maxFloat =
                    static_cast<double>(std::numeric_limits<float>::max());
                for (std::size_t lane = 0; lane < 4u; ++lane) {
                    const QJsonValue laneValue = lanes.at(
                        static_cast<qsizetype>(lane));
                    const double number = laneValue.toDouble(
                        std::numeric_limits<double>::quiet_NaN());
                    if (!laneValue.isDouble() || !std::isfinite(number) ||
                        std::abs(number) > maxFloat) {
                        return fail("typed socket default contains an invalid number");
                    }
                    input.operand.defaultValue[lane] =
                        static_cast<float>(number);
                }
                input.operand.hasDefaultValue = true;
            }
            if (input.operand.usesNodeSemanticDefault ==
                input.operand.hasDefaultValue) {
                return fail("typed socket default policy and value disagree");
            }

            const QJsonValue sourceValue =
                operandObject.value(QStringLiteral("source"));
            if (sourceValue.isNull() || sourceValue.isUndefined()) {
                input.operand.connected = false;
                if (input.operand.sourceType != input.valueType) {
                    return fail("unconnected typed socket source type differs from its value type");
                }
            } else {
                if (!sourceValue.isObject()) {
                    return fail("typed socket source must be an object or null");
                }
                const QJsonObject sourceObject = sourceValue.toObject();
                const QJsonValue nodeIdValue =
                    sourceObject.value(QStringLiteral("nodeId"));
                const QJsonValue sourceSocketValue =
                    sourceObject.value(QStringLiteral("socketId"));
                unsigned int sourceNodeIndex = 0u;
                if (!nodeIdValue.isString() || nodeIdValue.toString().isEmpty() ||
                    !sourceSocketValue.isString() ||
                    sourceSocketValue.toString().isEmpty() ||
                    !parseUnsignedIndex(
                        sourceObject.value(QStringLiteral("valueNodeIndex")),
                        sourceNodeIndex) ||
                    input.operand.sourceType != input.valueType) {
                    return fail("typed socket source reference is incomplete");
                }
                input.operand.connected = true;
                input.operand.sourceNodeId = nodeIdValue.toString().toStdString();
                input.operand.sourceOutput =
                    sourceSocketValue.toString().toStdString();
                input.operand.hasSourceNodeIndex = true;
                input.operand.sourceNodeIndex = sourceNodeIndex;
            }
            return true;
        };

        const auto createSchemaNode = [&](const std::string& operation,
                                          const std::string& nodeId,
                                          const QJsonObject& parameters,
                                          std::unique_ptr<ShaderNodeBase>& node) {
            node = matCreateNode(operation, nodeId, parameters);
            if (!node) {
                return fail("typed program operation has no registered Core node schema");
            }
            matReadParams(node.get(), parameters);
            std::string socketDefaultError;
            if (!matReadSocketDefaults(node.get(), parameters,
                                       socketDefaultError)) {
                return fail("typed program socket defaults do not match the Core node schema");
            }
            QJsonObject canonicalParameters;
            matWriteParams(node.get(), canonicalParameters);
            if (canonicalParameters != parameters) {
                return fail("typed program parameters do not match the Core node schema");
            }
            return true;
        };
        const auto validateSchemaInputs = [&](const ShaderNodeBase& schemaNode,
                                              std::size_t encodedInputCount,
                                              auto&& encodedInputAt) {
            std::size_t encodedIndex = 0u;
            for (const auto& pin : schemaNode.inputs) {
                if (!pin || !pin->isInput) {
                    return fail("registered node schema contains an invalid input pin");
                }
                if (pin->type == PinType::Shader) {
                    continue;
                }
                if (encodedIndex >= encodedInputCount) {
                    return fail("typed program omits a registered operation input socket");
                }
                auto& encodedInput = encodedInputAt(encodedIndex);
                if (encodedInput.socketId != pin->name ||
                    encodedInput.valueType != pin->type ||
                    encodedInput.operand.hasDefaultValue != pin->hasDefaultValue ||
                    encodedInput.operand.usesNodeSemanticDefault ==
                        pin->hasDefaultValue) {
                    return fail("typed operation input differs from its registered socket schema");
                }
                if (pin->hasDefaultValue) {
                    for (std::size_t lane = 0u; lane < 4u; ++lane) {
                        if (encodedInput.operand.defaultValue[lane] !=
                            pin->defaultValue[lane]) {
                            return fail("typed operation input default differs from its registered socket schema");
                        }
                    }
                }
                if (typedSchemaVersion >= 2) {
                    const MaterialGraphValueSemantic expectedSemantic =
                        matValueSemanticForPin(&schemaNode, pin.get());
                    const MaterialGraphSemanticInputPolicy expectedPolicy =
                        matSemanticInputPolicyForPin(&schemaNode, pin.get());
                    if (!matValueSemanticMatches(encodedInput.semantic,
                                                 expectedSemantic) ||
                        encodedInput.semanticInputPolicy != expectedPolicy) {
                        return fail("typed operation input semantic differs from its registered socket schema");
                    }
                }
                ++encodedIndex;
            }
            if (encodedIndex != encodedInputCount) {
                return fail("typed program declares an unregistered operation input socket");
            }
            return true;
        };
        const auto validateSchemaOutputs = [&](const ShaderNodeBase& schemaNode,
                                               auto& encodedOutputs) {
            std::size_t encodedIndex = 0u;
            for (const auto& pin : schemaNode.outputs) {
                if (!pin || pin->isInput) {
                    return fail("registered node schema contains an invalid output pin");
                }
                if (pin->type == PinType::Shader) {
                    continue;
                }
                if (encodedIndex >= encodedOutputs.size()) {
                    return fail("typed program omits a registered operation output socket");
                }
                auto& encodedOutput = encodedOutputs[encodedIndex];
                if (encodedOutput.socketId != pin->name ||
                    encodedOutput.valueType != pin->type) {
                    return fail("typed operation output differs from its registered socket schema");
                }
                if (typedSchemaVersion >= 2 &&
                    !matValueSemanticMatches(
                        encodedOutput.semantic,
                        matValueSemanticForPin(&schemaNode, pin.get()))) {
                    return fail("typed operation output semantic differs from its registered socket schema");
                }
                ++encodedIndex;
            }
            if (encodedIndex != encodedOutputs.size()) {
                return fail("typed program declares an unregistered operation output socket");
            }
            return true;
        };
        const QJsonValue valueProgramValue =
            root.value(QStringLiteral("valueProgram"));
        if (!valueProgramValue.isObject()) {
            fail("typed material program has no value program");
            return result;
        }
        const QJsonObject valueProgramObject = valueProgramValue.toObject();
        if (valueProgramObject.value(QStringLiteral("schemaId")).toString() !=
                QStringLiteral("artifact.material-value-program") ||
            parseSchemaVersion(
                valueProgramObject.value(QStringLiteral("schemaVersion"))) !=
                static_cast<int>(result.valueProgram.schemaVersion)) {
            fail("unsupported typed value program schema");
            return result;
        }
        const QJsonValue valueNodesValue =
            valueProgramObject.value(QStringLiteral("nodes"));
        if (!valueNodesValue.isArray()) {
            fail("typed value program nodes must be an array");
            return result;
        }
        const QJsonArray valueNodes = valueNodesValue.toArray();
        if (valueNodes.size() > static_cast<qsizetype>(
                std::numeric_limits<unsigned int>::max())) {
            fail("typed value program exceeds its node-index limit");
            return result;
        }
        result.valueProgram.nodes.reserve(
            static_cast<std::size_t>(valueNodes.size()));
        ArtifactCore::ArtifactHashMap<std::string, bool> uniqueNodeIds;
        uniqueNodeIds.reserve(static_cast<std::size_t>(valueNodes.size()));
        for (const QJsonValue& nodeValue : valueNodes) {
            if (!nodeValue.isObject()) {
                fail("typed value program node must be an object");
                return result;
            }
            const QJsonObject nodeObject = nodeValue.toObject();
            const QJsonValue nodeIdValue =
                nodeObject.value(QStringLiteral("nodeId"));
            const QJsonValue operationValue =
                nodeObject.value(QStringLiteral("operation"));
            if (!nodeIdValue.isString() || nodeIdValue.toString().isEmpty() ||
                !operationValue.isString() || operationValue.toString().isEmpty()) {
                fail("typed value program node ID or operation is missing");
                return result;
            }
            MaterialGraphValueNode node;
            node.nodeId = nodeIdValue.toString().toStdString();
            node.operation = operationValue.toString().toStdString();
            const auto* currentOperationDescriptor =
                findCurrentMaterialGraphValueOperationDescriptor(node.operation);
            if (!currentOperationDescriptor) {
                fail("typed value program operation identifier is unknown or is not a value operation");
                return result;
            }
            if (typedSchemaVersion >= 3) {
                const QJsonValue semanticIdValue = nodeObject.value(
                    QStringLiteral("operationSemanticId"));
                const int operationSchemaVersion = parseSchemaVersion(
                    nodeObject.value(QStringLiteral("operationSchemaVersion")));
                const auto* operationDescriptor = operationSchemaVersion > 0
                    ? findMaterialGraphValueOperationDescriptor(
                          node.operation,
                          static_cast<unsigned int>(operationSchemaVersion))
                    : nullptr;
                if (!semanticIdValue.isString() ||
                    !operationDescriptor ||
                    semanticIdValue.toString().toStdString() !=
                        operationDescriptor->semanticId ||
                    operationSchemaVersion <= 0) {
                    fail("typed value operation identity or schema version is unsupported");
                    return result;
                }
                node.operationSemanticId =
                    semanticIdValue.toString().toStdString();
                node.operationSchemaVersion =
                    static_cast<unsigned int>(operationSchemaVersion);
            } else {
                const auto* legacyOperationDescriptor =
                    findMaterialGraphValueOperationDescriptor(node.operation, 1u);
                if (!legacyOperationDescriptor) {
                    fail("typed legacy value operation has no version-1 contract");
                    return result;
                }
                node.operationSemanticId =
                    legacyOperationDescriptor->semanticId;
                node.operationSchemaVersion =
                    legacyOperationDescriptor->schemaVersion;
            }
            if (!uniqueNodeIds.tryEmplace(node.nodeId, true).second) {
                fail("typed material program has duplicate node IDs");
                return result;
            }

            const QJsonValue inputsValue =
                nodeObject.value(QStringLiteral("inputs"));
            if (!inputsValue.isArray()) {
                fail("typed value node inputs must be an array");
                return result;
            }
            const QJsonArray inputs = inputsValue.toArray();
            node.inputs.reserve(static_cast<std::size_t>(inputs.size()));
            ArtifactCore::ArtifactHashMap<std::string, bool> uniqueInputs;
            uniqueInputs.reserve(static_cast<std::size_t>(inputs.size()));
            for (const QJsonValue& inputValue : inputs) {
                MaterialGraphSurfaceInput parsedInput;
                if (!parseInput(inputValue, parsedInput)) return result;
                if (!uniqueInputs.tryEmplace(parsedInput.socketId, true).second) {
                    fail("typed value node has duplicate input sockets");
                    return result;
                }
                MaterialGraphValueInput parsedValueInput;
                parsedValueInput.socketId = parsedInput.socketId;
                parsedValueInput.valueType = parsedInput.valueType;
                parsedValueInput.operand = parsedInput.operand;
                parsedValueInput.semantic = parsedInput.semantic;
                parsedValueInput.semanticInputPolicy =
                    parsedInput.semanticInputPolicy;
                node.inputs.append(std::move(parsedValueInput));
            }

            const QJsonValue outputsValue =
                nodeObject.value(QStringLiteral("outputs"));
            if (!outputsValue.isArray()) {
                fail("typed value node outputs must be an array");
                return result;
            }
            const QJsonArray outputs = outputsValue.toArray();
            node.outputs.reserve(static_cast<std::size_t>(outputs.size()));
            ArtifactCore::ArtifactHashMap<std::string, bool> uniqueOutputs;
            uniqueOutputs.reserve(static_cast<std::size_t>(outputs.size()));
            for (const QJsonValue& outputValue : outputs) {
                if (!outputValue.isObject()) {
                    fail("typed value node output must be an object");
                    return result;
                }
                const QJsonObject outputObject = outputValue.toObject();
                const QJsonValue socketIdValue =
                    outputObject.value(QStringLiteral("socketId"));
                MaterialGraphValueOutput output;
                if (!socketIdValue.isString() || socketIdValue.toString().isEmpty() ||
                    !parsePinType(outputObject.value(QStringLiteral("valueType")),
                                  output.valueType) ||
                    output.valueType == PinType::Shader) {
                    fail("typed value node output has an invalid socket ID or type");
                    return result;
                }
                output.socketId = socketIdValue.toString().toStdString();
                if (typedSchemaVersion >= 2 &&
                    (!matParseValueSemantic(
                         outputObject.value(QStringLiteral("semantic")),
                         output.semantic) ||
                     !matValueSemanticFitsType(output.semantic,
                                               output.valueType))) {
                    fail("typed value node output semantic contract is invalid");
                    return result;
                }
                if (!uniqueOutputs.tryEmplace(output.socketId, true).second) {
                    fail("typed value node has duplicate output sockets");
                    return result;
                }
                node.outputs.append(std::move(output));
            }
            QJsonObject nodeParameters;
            if (!parseParameters(nodeObject.value(QStringLiteral("parameters")),
                                 node.parameters, nodeParameters)) {
                return result;
            }
            std::unique_ptr<ShaderNodeBase> schemaNode;
            if (!createSchemaNode(node.operation, node.nodeId, nodeParameters,
                                  schemaNode) ||
                !validateSchemaInputs(
                    *schemaNode, node.inputs.size(),
                    [&node](std::size_t index)
                        -> MaterialGraphValueInput& {
                        return node.inputs[index];
                    }) ||
                !validateSchemaOutputs(*schemaNode, node.outputs)) {
                return result;
            }
            result.valueProgram.nodes.append(std::move(node));
        }

        for (std::size_t nodeIndex = 0;
             nodeIndex < result.valueProgram.nodes.size(); ++nodeIndex) {
            const MaterialGraphValueNode& node =
                result.valueProgram.nodes[nodeIndex];
            for (const MaterialGraphValueInput& input : node.inputs) {
                if (!input.operand.connected) {
                    if (input.operand.hasSourceNodeIndex ||
                        !input.operand.sourceNodeId.empty() ||
                        !input.operand.sourceOutput.empty()) {
                        fail("unconnected value socket contains a source reference");
                        return result;
                    }
                    continue;
                }
                const unsigned int sourceIndex =
                    input.operand.sourceNodeIndex;
                if (!input.operand.hasSourceNodeIndex ||
                    sourceIndex >= nodeIndex ||
                    sourceIndex >= result.valueProgram.nodes.size()) {
                    fail("value program link is not topologically ordered");
                    return result;
                }
                const MaterialGraphValueNode& sourceNode =
                    result.valueProgram.nodes[sourceIndex];
                if (sourceNode.nodeId != input.operand.sourceNodeId) {
                    fail("value program link node ID does not match its index");
                    return result;
                }
                bool foundOutput = false;
                for (const MaterialGraphValueOutput& output : sourceNode.outputs) {
                    if (output.socketId == input.operand.sourceOutput &&
                        output.valueType == input.operand.sourceType) {
                        if (typedSchemaVersion >= 2 &&
                            !matValueSemanticLinkCompatible(
                                output.semantic, input.semantic,
                                input.semanticInputPolicy)) {
                            fail("value program link violates its semantic space contract");
                            return result;
                        }
                        foundOutput = true;
                        break;
                    }
                }
                if (!foundOutput) {
                    fail("value program link references a missing or incompatible output");
                    return result;
                }
            }
        }

        const QJsonValue surfaceProgramValue =
            root.value(QStringLiteral("surfaceProgram"));
        if (!surfaceProgramValue.isObject()) {
            fail("typed material program has no surface program");
            return result;
        }
        const QJsonObject surfaceProgramObject = surfaceProgramValue.toObject();
        if (surfaceProgramObject.value(QStringLiteral("schemaId")).toString() !=
                QStringLiteral("artifact.material-surface-program") ||
            parseSchemaVersion(
                surfaceProgramObject.value(QStringLiteral("schemaVersion"))) !=
                typedSchemaVersion) {
            fail("unsupported typed surface program schema");
            return result;
        }
        const QJsonValue surfaceNodesValue =
            surfaceProgramObject.value(QStringLiteral("nodes"));
        if (!surfaceNodesValue.isArray()) {
            fail("typed surface program nodes must be an array");
            return result;
        }
        const QJsonArray surfaceNodes = surfaceNodesValue.toArray();
        if (surfaceNodes.size() > static_cast<qsizetype>(
                std::numeric_limits<unsigned int>::max())) {
            fail("typed surface program exceeds its node-index limit");
            return result;
        }
        result.surfaceProgram.nodes.reserve(
            static_cast<std::size_t>(surfaceNodes.size()));
        const auto parseSurfaceKind = [](const QJsonValue& value,
                                         MaterialGraphSurfaceNodeKind& kind) {
            if (!value.isString()) return false;
            const QString name = value.toString();
            if (name == QStringLiteral("defaultPrincipled"))
                kind = MaterialGraphSurfaceNodeKind::DefaultPrincipled;
            else if (name == QStringLiteral("principled"))
                kind = MaterialGraphSurfaceNodeKind::Principled;
            else if (name == QStringLiteral("diffuse"))
                kind = MaterialGraphSurfaceNodeKind::Diffuse;
            else if (name == QStringLiteral("glossy"))
                kind = MaterialGraphSurfaceNodeKind::Glossy;
            else if (name == QStringLiteral("glass"))
                kind = MaterialGraphSurfaceNodeKind::Glass;
            else if (name == QStringLiteral("holdout"))
                kind = MaterialGraphSurfaceNodeKind::Holdout;
            else if (name == QStringLiteral("emission"))
                kind = MaterialGraphSurfaceNodeKind::Emission;
            else if (name == QStringLiteral("mix"))
                kind = MaterialGraphSurfaceNodeKind::Mix;
            else return false;
            return true;
        };
        const auto parseSurfaceReference = [&](const QJsonValue& value,
                                               unsigned int ownerIndex,
                                               bool requireEarlier,
                                               unsigned int& nodeIndex) {
            if (!value.isObject()) {
                return fail("surface node reference must be an object");
            }
            const QJsonObject reference = value.toObject();
            if (!parseUnsignedIndex(reference.value(QStringLiteral("nodeIndex")),
                                    nodeIndex) ||
                nodeIndex >= result.surfaceProgram.nodes.size() ||
                (requireEarlier && nodeIndex >= ownerIndex)) {
                return fail("surface node reference index is invalid");
            }
            const QJsonValue nodeId = reference.value(QStringLiteral("nodeId"));
            const MaterialGraphSurfaceNode& referenced =
                result.surfaceProgram.nodes[nodeIndex];
            if (referenced.kind ==
                MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                if (!nodeId.isNull()) {
                    return fail("default surface reference must have a null node ID");
                }
            } else if (!nodeId.isString() ||
                       nodeId.toString().toStdString() != referenced.nodeId) {
                return fail("surface node reference ID does not match its index");
            }
            return true;
        };
        for (qsizetype nodeOffset = 0;
             nodeOffset < surfaceNodes.size(); ++nodeOffset) {
            const QJsonValue nodeValue = surfaceNodes.at(nodeOffset);
            if (!nodeValue.isObject()) {
                fail("typed surface program node must be an object");
                return result;
            }
            const QJsonObject nodeObject = nodeValue.toObject();
            MaterialGraphSurfaceNode node;
            if (!parseSurfaceKind(nodeObject.value(QStringLiteral("kind")),
                                  node.kind)) {
                fail("typed surface program node kind is unknown");
                return result;
            }
            if (typedSchemaVersion >= 4) {
                const QJsonValue operationValue =
                    nodeObject.value(QStringLiteral("operation"));
                const QJsonValue semanticIdValue =
                    nodeObject.value(QStringLiteral("operationSemanticId"));
                const int operationSchemaVersion = parseSchemaVersion(
                    nodeObject.value(QStringLiteral("operationSchemaVersion")));
                const auto* descriptor = operationSchemaVersion > 0
                    ? findMaterialGraphSurfaceOperationDescriptor(
                          node.kind,
                          static_cast<unsigned int>(operationSchemaVersion))
                    : nullptr;
                if (!operationValue.isString() ||
                    !semanticIdValue.isString() || !descriptor ||
                    operationValue.toString().toStdString() !=
                        descriptor->operationId ||
                    semanticIdValue.toString().toStdString() !=
                        descriptor->semanticId) {
                    fail("typed surface operation identity or schema version is unsupported");
                    return result;
                }
                node.operation = operationValue.toString().toStdString();
                node.operationSemanticId =
                    semanticIdValue.toString().toStdString();
                node.operationSchemaVersion =
                    static_cast<unsigned int>(operationSchemaVersion);
            } else {
                const auto* legacyDescriptor =
                    findMaterialGraphSurfaceOperationDescriptor(node.kind, 1u);
                if (!legacyDescriptor) {
                    fail("typed legacy surface kind has no version-1 operation contract");
                    return result;
                }
                node.operation = legacyDescriptor->operationId;
                node.operationSemanticId = legacyDescriptor->semanticId;
                node.operationSchemaVersion = legacyDescriptor->schemaVersion;
            }
            const QJsonValue nodeIdValue =
                nodeObject.value(QStringLiteral("nodeId"));
            if (node.kind == MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                if (nodeOffset != 0 || !nodeIdValue.isNull()) {
                    fail("default Principled must be the first node with a null ID");
                    return result;
                }
            } else {
                if (!nodeIdValue.isString() || nodeIdValue.toString().isEmpty()) {
                    fail("typed surface program node ID is missing");
                    return result;
                }
                node.nodeId = nodeIdValue.toString().toStdString();
                if (!uniqueNodeIds.tryEmplace(node.nodeId, true).second) {
                    fail("typed material program has duplicate node IDs");
                    return result;
                }
            }
            QJsonObject nodeParameters;
            if (!parseParameters(nodeObject.value(QStringLiteral("parameters")),
                                 node.parameters, nodeParameters)) {
                return result;
            }
            const QJsonValue inputsValue =
                nodeObject.value(QStringLiteral("inputs"));
            if (!inputsValue.isArray()) {
                fail("typed surface node inputs must be an array");
                return result;
            }
            const QJsonArray inputs = inputsValue.toArray();
            node.valueInputs.reserve(static_cast<std::size_t>(inputs.size()));
            ArtifactCore::ArtifactHashMap<std::string, bool> uniqueInputs;
            uniqueInputs.reserve(static_cast<std::size_t>(inputs.size()));
            for (const QJsonValue& inputValue : inputs) {
                MaterialGraphSurfaceInput input;
                if (!parseInput(inputValue, input)) return result;
                if (!uniqueInputs.tryEmplace(input.socketId, true).second) {
                    fail("typed surface node has duplicate value inputs");
                    return result;
                }
                node.valueInputs.append(std::move(input));
            }
            if (node.kind == MaterialGraphSurfaceNodeKind::Mix) {
                if (!node.valueInputs.isEmpty() ||
                    !parseInput(nodeObject.value(QStringLiteral("factor")),
                                node.factor)) {
                    if (result.error.empty()) {
                        fail("Mix surface node contains invalid inputs");
                    }
                    return result;
                }
                node.hasFactor = true;
                if (node.factor.valueType != PinType::Float ||
                    nodeObject.value(QStringLiteral("factorPolicy")).toString() !=
                        QStringLiteral("saturate01") ||
                    nodeObject.value(QStringLiteral("aWeightPolicy")).toString() !=
                        QStringLiteral("oneMinusFactor") ||
                    nodeObject.value(QStringLiteral("bWeightPolicy")).toString() !=
                        QStringLiteral("factor")) {
                    fail("Mix surface node has unsupported weighting semantics");
                    return result;
                }
                const unsigned int ownerIndex =
                    static_cast<unsigned int>(result.surfaceProgram.nodes.size());
                if (!parseSurfaceReference(nodeObject.value(QStringLiteral("a")),
                                           ownerIndex, true,
                                           node.branchAIndex) ||
                    !parseSurfaceReference(nodeObject.value(QStringLiteral("b")),
                                           ownerIndex, true,
                                           node.branchBIndex)) {
                    return result;
                }
            } else if (node.kind == MaterialGraphSurfaceNodeKind::DefaultPrincipled &&
                       (!node.valueInputs.isEmpty() ||
                        !node.parameters.isEmpty())) {
                fail("synthetic default Principled cannot contain inputs or parameters");
                return result;
            }
            if (node.kind == MaterialGraphSurfaceNodeKind::Holdout &&
                nodeObject.value(QStringLiteral("coveragePolicy")).toString() !=
                    QStringLiteral("zero")) {
                fail("Holdout surface node must declare zero coverage");
                return result;
            }
            if (node.kind != MaterialGraphSurfaceNodeKind::DefaultPrincipled) {
                std::unique_ptr<ShaderNodeBase> schemaNode;
                if (node.operation.empty() ||
                    !createSchemaNode(node.operation, node.nodeId,
                                      nodeParameters, schemaNode)) {
                    return result;
                }
                if (schemaNode->outputs.size() != 1u ||
                    !schemaNode->outputs[0] ||
                    schemaNode->outputs[0]->isInput ||
                    schemaNode->outputs[0]->type != PinType::Shader) {
                    fail("surface operation must declare exactly one Shader output");
                    return result;
                }
                if (node.kind == MaterialGraphSurfaceNodeKind::Mix) {
                    if (!node.hasFactor || !node.valueInputs.isEmpty() ||
                        !validateSchemaInputs(
                            *schemaNode, 1u,
                            [&node](std::size_t)
                                -> MaterialGraphSurfaceInput& {
                                return node.factor;
                            })) {
                        if (result.error.empty()) {
                            fail("Mix surface inputs differ from the registered operation schema");
                        }
                        return result;
                    }
                } else if (node.hasFactor ||
                           !validateSchemaInputs(
                               *schemaNode, node.valueInputs.size(),
                               [&node](std::size_t index)
                                   -> MaterialGraphSurfaceInput& {
                                   return node.valueInputs[index];
                               })) {
                    if (result.error.empty()) {
                        fail("surface inputs differ from the registered operation schema");
                    }
                    return result;
                }
            }
            result.surfaceProgram.nodes.append(std::move(node));
        }

        for (const MaterialGraphSurfaceNode& node : result.surfaceProgram.nodes) {
            const auto validateOperand = [&](const MaterialGraphSurfaceInput& input) {
                if (!input.operand.connected) {
                    if (input.operand.hasSourceNodeIndex ||
                        !input.operand.sourceNodeId.empty() ||
                        !input.operand.sourceOutput.empty()) {
                        return fail("unconnected surface socket contains a source reference");
                    }
                    return true;
                }
                const unsigned int sourceIndex =
                    input.operand.sourceNodeIndex;
                if (!input.operand.hasSourceNodeIndex ||
                    sourceIndex >= result.valueProgram.nodes.size()) {
                    return fail("surface socket references an invalid value node index");
                }
                const MaterialGraphValueNode& sourceNode =
                    result.valueProgram.nodes[sourceIndex];
                if (sourceNode.nodeId != input.operand.sourceNodeId) {
                    return fail("surface socket value node ID does not match its index");
                }
                for (const MaterialGraphValueOutput& output : sourceNode.outputs) {
                    if (output.socketId == input.operand.sourceOutput &&
                        output.valueType == input.operand.sourceType) {
                        if (typedSchemaVersion >= 2 &&
                            !matValueSemanticLinkCompatible(
                                output.semantic, input.semantic,
                                input.semanticInputPolicy)) {
                            return fail("surface link violates its semantic space contract");
                        }
                        return true;
                    }
                }
                return fail("surface socket references a missing or incompatible value output");
            };
            for (const MaterialGraphSurfaceInput& input : node.valueInputs) {
                if (!validateOperand(input)) return result;
            }
            if (node.hasFactor && !validateOperand(node.factor)) return result;
        }

        const QJsonValue outputValue =
            surfaceProgramObject.value(QStringLiteral("output"));
        if (!outputValue.isObject()) {
            fail("typed surface program has no output object");
            return result;
        }
        const QJsonObject outputObject = outputValue.toObject();
        if (!parseSurfaceReference(outputObject.value(QStringLiteral("surface")),
                                   std::numeric_limits<unsigned int>::max(), false,
                                   result.surfaceProgram.output.surfaceNodeIndex)) {
            return result;
        }
        const QJsonValue displacementValue =
            outputObject.value(QStringLiteral("displacement"));
        if (!displacementValue.isNull() && !displacementValue.isUndefined()) {
            if (!parseInput(displacementValue,
                            result.surfaceProgram.output.displacement) ||
                !result.surfaceProgram.output.displacement.operand.connected) {
                if (result.error.empty()) {
                    fail("surface displacement must reference a value output");
                }
                return result;
            }
            result.surfaceProgram.output.hasDisplacement = true;
        }
        const QJsonValue volumeValue = outputObject.value(QStringLiteral("volume"));
        if (!volumeValue.isNull() && !volumeValue.isUndefined()) {
            fail("typed surface program schema does not support Volume output");
            return result;
        }
        if (result.surfaceProgram.nodes.isEmpty() ||
            result.surfaceProgram.output.surfaceNodeIndex >=
                result.surfaceProgram.nodes.size()) {
            fail("typed surface output references a missing surface node");
            return result;
        }
        if (result.surfaceProgram.output.hasDisplacement) {
            const MaterialGraphSurfaceInput& displacement =
                result.surfaceProgram.output.displacement;
            if (displacement.valueType == PinType::Texture2D ||
                displacement.valueType == PinType::Shader ||
                !displacement.operand.hasSourceNodeIndex ||
                displacement.operand.sourceNodeIndex >=
                    result.valueProgram.nodes.size()) {
                fail("surface displacement has an invalid value type or source");
                return result;
            }
            const MaterialGraphValueNode& sourceNode = result.valueProgram.nodes[
                displacement.operand.sourceNodeIndex];
            if (sourceNode.nodeId != displacement.operand.sourceNodeId) {
                fail("surface displacement value node ID does not match its index");
                return result;
            }
            bool foundOutput = false;
            for (const MaterialGraphValueOutput& output : sourceNode.outputs) {
                if (output.socketId == displacement.operand.sourceOutput &&
                    output.valueType == displacement.operand.sourceType) {
                    foundOutput = true;
                    break;
                }
            }
            if (!foundOutput) {
                fail("surface displacement references a missing value output");
                return result;
            }
        }

        const QByteArray canonicalBytes =
            QJsonDocument(root).toJson(QJsonDocument::Compact);
        std::uint64_t typedProgramHash = 14695981039346656037ULL;
        for (const unsigned char byte : canonicalBytes) {
            typedProgramHash ^= byte;
            typedProgramHash *= 1099511628211ULL;
        }
        result.typedProgramHashHex =
            shaderFmt("{:016x}", typedProgramHash);
        result.ok = true;
        return result;
    }

} // namespace ShaderNode
} // namespace Artifact
