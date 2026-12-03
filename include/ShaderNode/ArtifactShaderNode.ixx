module;

#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <unordered_map>
#include <set>
#include <unordered_set>
#include <memory>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <any>
#include <atomic>
#include <queue>
#include <deque>
#include <list>
#include <tuple>
#include <numeric>
#include <regex>
#include <random>
export module Artifact.ShaderNode.Core;

import Core.ArtifactArray;

export namespace Artifact {
namespace ShaderNode {

    enum class PinType {
        Float,
        Vector2,
        Vector3,
        Vector4,
        Texture2D,
        // Surface-shader link. Core preserves a typed closure/Mix graph;
        // the current raster adapter supports a bounded set of closure kinds.
        Shader
    };

    // Semantic labels refine numeric PinType values without coupling them to
    // a shader language or renderer-specific representation.
    enum class MaterialGraphValueSemanticKind {
        Unspecified,
        Position,
        Direction,
        Normal,
        TextureCoordinate
    };

    enum class MaterialGraphCoordinateSpace {
        Unspecified,
        Object,
        World,
        Tangent,
        UV0,
        UV1
    };

    enum class MaterialGraphValueNormalization {
        None,
        NormalizeAtConsumer
    };

    // Permits a generic numeric source to be interpreted in a socket's
    // declared space, preserving intentional custom-vector use.
    enum class MaterialGraphSemanticInputPolicy {
        Any,
        InterpretUnspecifiedInTargetSpace
    };

    struct MaterialGraphValueSemantic {
        MaterialGraphValueSemanticKind kind =
            MaterialGraphValueSemanticKind::Unspecified;
        MaterialGraphCoordinateSpace coordinateSpace =
            MaterialGraphCoordinateSpace::Unspecified;
        MaterialGraphValueNormalization normalization =
            MaterialGraphValueNormalization::None;
    };

    class ShaderNodeBase;

    class Pin {
    public:
        std::string name;
        PinType type;
        ShaderNodeBase* owner;
        bool isInput;
        float defaultValue[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        bool hasDefaultValue = false;
        std::string getDefaultValueString() const;
    };

    class Link {
    public:
        Pin* fromPin;
        Pin* toPin;
    };

    // ノードの状態
    enum class NodeState {
        Clean,
        Dirty,
        Evaluating,
        Cached
    };

    // デバッグ表示用のノード情報
    struct NodeDebugInfo {
        std::string id;
        std::string name;
        NodeState state;
        std::string lastDirtyReason;
        float lastExecutionTimeMs;
        std::vector<std::string> dependencies; // 入力元のID
    };

    class ShaderNodeBase {
    public:
        std::string id;
        std::string name;
        std::vector<std::unique_ptr<Pin>> inputs;
        std::vector<std::unique_ptr<Pin>> outputs;
        
        NodeState state = NodeState::Dirty;
        std::string lastDirtyReason = "Initial";
        float lastExecutionTimeMs = 0.0f;

        virtual ~ShaderNodeBase() = default;
        virtual std::string generateHLSL() const = 0;

        // デバッグ情報の取得
        NodeDebugInfo getDebugInfo() const;
        
        // 状態更新
        void markDirty(const std::string& reason);
        
    protected:
        void addInput(const std::string& name, PinType type);
        void addOutput(const std::string& name, PinType type);
    };

    // A simple color output node
    class ColorNode : public ShaderNodeBase {
    public:
        float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
        ColorNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // The final output node
    class OutputNode : public ShaderNodeBase {
    public:
        OutputNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Math Add node
    class AddNode : public ShaderNodeBase {
    public:
        AddNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // --- Blender-style material graph (realtime lowering) ---
    // The MeshRenderer evaluates each flattened Principled/Diffuse/Glossy/Emission
    // closure independently, then combines branch radiance using Mix Shader
    // weights. The graph remains limited to the closure kinds declared here.
    // compileMaterialGraph() emits helperHlsl (global scope) and blockHlsl
    // (the per-closure evaluator body after its texture samples). The body
    // selects graphClosureIndex and sets closureWeight plus the
    // graphBaseColor/Metallic/Roughness/Emission/Alpha/Normal/Occlusion values.
    // Graph expressions use the existing Raster MeshRenderer pixel-shader
    // context; this is not arbitrary shader source.
    std::string sanitizeShaderId(const std::string& id);

    class ValueNode : public ShaderNodeBase {
    public:
        float value = 0.0f;
        ValueNode(const std::string& nodeId, float v = 0.0f);
        std::string generateHLSL() const override;
    };

    class RGBNode : public ShaderNodeBase {
    public:
        float r = 0.5f, g = 0.5f, b = 0.5f, a = 1.0f;
        RGBNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Phase 1 exposes mesh UV0 (UV) and UV1; Blender TexCoord has more sockets.
    class TexCoordNode : public ShaderNodeBase {
    public:
        TexCoordNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Geometry: world-space position/normal plus the incoming
    // ray direction (Position -> Camera). Uses PSMain In + SceneCamera.
    class GeometryNode : public ShaderNodeBase {
    public:
        GeometryNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Fresnel (dielectric Schlick with IOR-derived F0).
    class FresnelNode : public ShaderNodeBase {
    public:
        FresnelNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Layer Weight. Fresnel is Schlick with fixed IOR 1.45.
    // Facing is a phase-1 interpretation (pow curve around the identity
    // at Blend 0.5); the exact Blender curve is unverified.
    class LayerWeightNode : public ShaderNodeBase {
    public:
        LayerWeightNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Blackbody (Tanner Helland approximation, clamped range).
    class BlackbodyNode : public ShaderNodeBase {
    public:
        BlackbodyNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Samples an already-bound material texture slot (no new SRB work).
    // Custom file-backed slots are out of scope for phase 1.
    class ImageTextureNode : public ShaderNodeBase {
    public:
        enum class Slot {
            BaseColor,
            Opacity,
            Emission,
            MetallicRoughness,
            Normal,
            Occlusion
        };
        Slot slot = Slot::BaseColor;
        // Stable project asset identity. Empty keeps the legacy material-slot
        // binding so version 1/2 graphs preserve their existing behavior.
        std::string assetId;
        // Color images use sRGB decoding; numeric maps use linear decoding.
        bool srgb = true;
        ImageTextureNode(const std::string& nodeId,
                         Slot s = Slot::BaseColor);
        std::string generateHLSL() const override;
    };

    // Procedural textures (HLSL-only, no bindings). Scale follows the
    // Blender convention (UV * Scale). Octaves are fixed (fbm x4).
    class NoiseTextureNode : public ShaderNodeBase {
    public:
        NoiseTextureNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    class VoronoiTextureNode : public ShaderNodeBase {
    public:
        VoronoiTextureNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender-style 3D checker; the host coordinate adapter may supply UV0
    // padded with zero when Vector is unconnected.
    class CheckerTextureNode : public ShaderNodeBase {
    public:
        CheckerTextureNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Gradient Texture modes over an explicit Vector3 input.
    class GradientTextureNode : public ShaderNodeBase {
    public:
        enum class Type : int {
            Linear = 0,
            Quadratic = 1,
            Easing = 2,
            Diagonal = 3,
            Radial = 4,
            QuadraticSphere = 5,
            Spherical = 6
        };

        Type gradientType = Type::Linear;
        GradientTextureNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Mix (legacy MixRGB): result = lerp(C1, blend(C1,C2), Fac).
    class MixRGBNode : public ShaderNodeBase {
    public:
        enum class Blend {
            Mix,
            Add,
            Multiply,
            Screen,
            Overlay,
            Darken,
            Lighten,
            Difference
        };
        Blend blend = Blend::Mix;
        bool clampFactor = true;
        bool clampResult = false;
        MixRGBNode(const std::string& nodeId, Blend b = Blend::Mix);
        std::string generateHLSL() const override;
    };

    // Blender Color Ramp: arbitrary stops, per-ramp interpolation.
    class ColorRampNode : public ShaderNodeBase {
    public:
        enum class Interp { Linear, Constant, Ease };
        struct Stop {
            float pos = 0.0f;
            float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
        };
        Interp interp = Interp::Linear;
        std::vector<Stop> stops;
        ColorRampNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    class MathNode : public ShaderNodeBase {
    public:
        // Vectorized over float4 (covers Blender Math + Vector Math use).
        // Single-operand ops use A only; Mix additionally uses Fac.
        enum class Op {
            Add, Subtract, Multiply, Divide, Mix,
            Sine, Cosine, Power, Minimum, Maximum,
            LessThan, GreaterThan, Modulo,
            Absolute, Floor, Ceil, Fract
        };
        Op op = Op::Add;
        bool clampResult = false;
        MathNode(const std::string& nodeId, Op operation = Op::Add);
        std::string generateHLSL() const override;
    };

    class PrincipledBSDFNode : public ShaderNodeBase {
    public:
        PrincipledBSDFNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Diffuse BSDF: diffuse-only closure with Lambert and rough diffuse.
    class DiffuseBSDFNode : public ShaderNodeBase {
    public:
        DiffuseBSDFNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Glossy BSDF, lowered as a colored metallic microfacet closure.
    class GlossyBSDFNode : public ShaderNodeBase {
    public:
        GlossyBSDFNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Glass BSDF, lowered through the raster environment-transmission path.
    class GlassBSDFNode : public ShaderNodeBase {
    public:
        GlassBSDFNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Holdout: zero-input closure producing zero alpha.
    class HoldoutNode : public ShaderNodeBase {
    public:
        HoldoutNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    class EmissionNode : public ShaderNodeBase {
    public:
        EmissionNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    class MixShaderNode : public ShaderNodeBase {
    public:
        MixShaderNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    class MaterialOutputNode : public ShaderNodeBase {
    public:
        bool active = false;
        MaterialOutputNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Normal Map: converts tangent-, object-, or world-space Color
    // input into a world-space Normal output. The direct tangent BSDF adapter
    // retains encoded data for a BSDF UV override.
    class NormalMapNode : public ShaderNodeBase {
    public:
        enum class Space { Tangent, Object, World };
        enum class Convention { OpenGL, DirectX };

        Space space = Space::Tangent;
        Convention convention = Convention::OpenGL;

        NormalMapNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Bump: height derivatives perturb the WORLD normal (Mikkelsen
    // unparametrized-surface form). Output is world space and can feed a BSDF
    // Normal input or Material Output Displacement.
    class BumpNode : public ShaderNodeBase {
    public:
        BumpNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Invert: lerp(Color, 1 - Color, Fac).
    class InvertNode : public ShaderNodeBase {
    public:
        InvertNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Gamma: per-channel pow(Color, Gamma), alpha passthrough.
    class GammaNode : public ShaderNodeBase {
    public:
        GammaNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Hue/Saturation/Value (standard HSV roundtrip helpers).
    class HueSatValNode : public ShaderNodeBase {
    public:
        HueSatValNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // RGB to BW luminance (Rec.709 weights).
    class LuminanceNode : public ShaderNodeBase {
    public:
        LuminanceNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Exposes the raw RGBA channels as scalar outputs so packed material maps
    // do not rely on implicit Vector4-to-Float casts.
    class SeparateColorNode : public ShaderNodeBase {
    public:
        enum class Mode { RGB, HSV, HSL };
        Mode mode = Mode::RGB;
        SeparateColorNode(const std::string& nodeId, Mode mode = Mode::RGB);
        std::string generateHLSL() const override;

    private:
        friend class NodeGraph;
        void configureOutputs();
    };

    // Combines RGB, HSV, or HSL scalar channels into an RGBA color.
    class CombineColorNode : public ShaderNodeBase {
    public:
        enum class Mode { RGB, HSV, HSL };
        Mode mode = Mode::RGB;
        CombineColorNode(const std::string& nodeId, Mode mode = Mode::RGB);
        std::string generateHLSL() const override;

    private:
        friend class NodeGraph;
        void configureInputs();
    };

    // Exposes Vector3 components as typed scalar outputs.
    class SeparateXYZNode : public ShaderNodeBase {
    public:
        SeparateXYZNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Combines three scalar inputs into a typed Vector3 output.
    class CombineXYZNode : public ShaderNodeBase {
    public:
        CombineXYZNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Vector Math Scale: Vector3 multiplied by a scalar Float.
    class Vector3ScaleNode : public ShaderNodeBase {
    public:
        Vector3ScaleNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Vector Math Dot Product: two Vector3 inputs to one Float.
    class Vector3DotNode : public ShaderNodeBase {
    public:
        Vector3DotNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Vector Math Cross Product: two Vector3 inputs to one Vector3.
    class Vector3CrossNode : public ShaderNodeBase {
    public:
        Vector3CrossNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Vector Math Distance: two Vector3 inputs to one Float.
    class Vector3DistanceNode : public ShaderNodeBase {
    public:
        Vector3DistanceNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Vector Math Length: one Vector3 input to one Float.
    class Vector3LengthNode : public ShaderNodeBase {
    public:
        Vector3LengthNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Vector Math Normalize, with a zero-vector result for zero input.
    class Vector3NormalizeNode : public ShaderNodeBase {
    public:
        Vector3NormalizeNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // A typed Vector Math node whose sockets follow the selected operation.
    class VectorMathNode : public ShaderNodeBase {
    public:
        enum class Op : int {
            Add = 0,
            Subtract = 1,
            Multiply = 2,
            Scale = 3,
            Dot = 4,
            Cross = 5,
            Distance = 6,
            Length = 7,
            Normalize = 8,
            Divide = 9,
            MultiplyAdd = 10,
            Project = 11,
            Reflect = 12,
            Refract = 13,
            Faceforward = 14,
            Absolute = 15,
            Power = 16,
            Sign = 17,
            Minimum = 18,
            Maximum = 19,
            Round = 20,
            Floor = 21,
            Ceil = 22,
            Fraction = 23,
            Modulo = 24,
            Wrap = 25,
            Snap = 26,
            Sine = 27,
            Cosine = 28,
            Tangent = 29
        };

        explicit VectorMathNode(const std::string& nodeId,
                                Op operation = Op::Add);
        Op operation() const noexcept;
        std::string generateHLSL() const override;

    private:
        friend class NodeGraph;
        Op operation_ = Op::Add;
        void configurePins();
    };

    // Two-dimensional UV scale/offset mapping with stable, editable defaults.
    class MappingNode : public ShaderNodeBase {
    public:
        float scaleX = 1.0f;
        float scaleY = 1.0f;
        float rotationRadians = 0.0f;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        MappingNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender-style 3D mapping modes. Location is only exposed in Point and
    // Texture modes; its default is retained while the socket is hidden.
    class Mapping3DNode : public ShaderNodeBase {
    public:
        enum class Type : int { Point = 0, Texture = 1, Vector = 2, Normal = 3 };
        Type mappingType = Type::Point;
        std::array<float, 3> locationDefault{0.0f, 0.0f, 0.0f};

        explicit Mapping3DNode(const std::string& nodeId,
                               Type type = Type::Point);
        std::string generateHLSL() const override;

    private:
        friend class NodeGraph;
        void configurePins();
    };

    // Blender Map Range (float mode; vector/color modes deferred).
    class MapRangeNode : public ShaderNodeBase {
    public:
        enum class Interp { Linear, Stepped, SmoothStep, SmootherStep };
        Interp interp = Interp::Linear;
        bool clampRange = true;
        MapRangeNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    // Blender Clamp (min/max auto-ordered).
    class ClampNode : public ShaderNodeBase {
    public:
        ClampNode(const std::string& nodeId);
        std::string generateHLSL() const override;
    };

    inline constexpr unsigned int MaxMaterialGraphTextureResources = 8u;
    inline constexpr unsigned int MaterialGraphTextureRegisterBase = 27u;

    struct MaterialGraphTextureResource {
        std::string assetId;
        bool srgb = true;
    };

    // Backend-neutral references from a surface socket into the value graph.
    // The referenced node/output and type are independent of generated HLSL.
    struct MaterialGraphValueOperand {
        bool connected = false;
        std::string sourceNodeId;
        std::string sourceOutput;
        PinType sourceType = PinType::Float;
        // Dense index into MaterialGraphValueProgram::nodes when the source
        // is a value operation in this compiled graph.
        bool hasSourceNodeIndex = false;
        unsigned int sourceNodeIndex = 0u;
        // True when fallback behavior comes from the source node/socket
        // contract instead of an explicit socket value.
        bool usesNodeSemanticDefault = true;
        bool hasDefaultValue = false;
        std::array<float, 4> defaultValue{0.0f, 0.0f, 0.0f, 1.0f};
    };

    struct MaterialGraphValueInput {
        std::string socketId;
        PinType valueType = PinType::Float;
        MaterialGraphValueOperand operand;
        // Required socket meaning; Unspecified accepts any semantic of the
        // matching numeric type.
        MaterialGraphValueSemantic semantic;
        MaterialGraphSemanticInputPolicy semanticInputPolicy =
            MaterialGraphSemanticInputPolicy::Any;
    };

    struct MaterialGraphValueOutput {
        std::string socketId;
        PinType valueType = PinType::Float;
        // Produced meaning, or Unspecified for generic values.
        MaterialGraphValueSemantic semantic;
    };

    enum class MaterialGraphValueParameterKind {
        Null,
        Boolean,
        Number,
        String,
        Object,
        Array
    };

    // A flattened, typed JSON parameter leaf. `path` is an RFC 6901 JSON
    // Pointer relative to the node's parameter object; Object and Array
    // entries retain empty containers and container boundaries.
    struct MaterialGraphValueParameter {
        std::string path;
        MaterialGraphValueParameterKind kind =
            MaterialGraphValueParameterKind::Null;
        bool booleanValue = false;
        double numberValue = 0.0;
        std::string stringValue;
    };

    // Backend-neutral value operation identity. The registry descriptor has
    // static lifetime; schemaVersion versions the operation's meaning and
    // parameter contract independently from the enclosing program schema.
    struct MaterialGraphValueOperationDescriptor {
        const char* operationId = nullptr;
        const char* semanticId = nullptr;
        unsigned int schemaVersion = 1u;
    };

    const MaterialGraphValueOperationDescriptor*
    findMaterialGraphValueOperationDescriptor(
        const std::string& operationId, unsigned int schemaVersion);
    // Returns the highest registered schema version for this operation ID.
    const MaterialGraphValueOperationDescriptor*
    findCurrentMaterialGraphValueOperationDescriptor(
        const std::string& operationId);

    // Topologically ordered value operation. `operation` uses the stable node
    // type identifier also stored in the canonical source graph. The semantic
    // ID and operation schema version make backend dispatch explicit.
    struct MaterialGraphValueNode {
        std::string nodeId;
        std::string operation;
        std::string operationSemanticId;
        unsigned int operationSchemaVersion = 1u;
        ArtifactCore::ArtifactArray<MaterialGraphValueInput> inputs;
        ArtifactCore::ArtifactArray<MaterialGraphValueOutput> outputs;
        ArtifactCore::ArtifactArray<MaterialGraphValueParameter> parameters;
    };

    inline constexpr unsigned int MaterialGraphValueProgramSchemaVersion = 3u;
    inline constexpr unsigned int MaterialGraphProgramSchemaVersion = 4u;

    struct MaterialGraphValueProgram {
        // Version 3 adds a versioned backend-neutral value operation registry.
        unsigned int schemaVersion = MaterialGraphValueProgramSchemaVersion;
        ArtifactCore::ArtifactArray<MaterialGraphValueNode> nodes;
    };

    struct MaterialGraphSurfaceInput {
        std::string socketId;
        PinType valueType = PinType::Float;
        MaterialGraphValueOperand operand;
        MaterialGraphValueSemantic semantic;
        MaterialGraphSemanticInputPolicy semanticInputPolicy =
            MaterialGraphSemanticInputPolicy::Any;
    };

    enum class MaterialGraphSurfaceNodeKind {
        DefaultPrincipled,
        Principled,
        Diffuse,
        Glossy,
        Glass,
        Holdout,
        Emission,
        Mix
    };

    struct MaterialGraphSurfaceOperationDescriptor {
        // Registry descriptors and their identifier strings have static lifetime.
        MaterialGraphSurfaceNodeKind kind =
            MaterialGraphSurfaceNodeKind::DefaultPrincipled;
        const char* operationId = nullptr;
        const char* semanticId = nullptr;
        unsigned int schemaVersion = 1u;
    };

    const MaterialGraphSurfaceOperationDescriptor*
    findMaterialGraphSurfaceOperationDescriptor(
        MaterialGraphSurfaceNodeKind kind, unsigned int schemaVersion);
    // Returns the highest registered schema version for this surface kind.
    const MaterialGraphSurfaceOperationDescriptor*
    findCurrentMaterialGraphSurfaceOperationDescriptor(
        MaterialGraphSurfaceNodeKind kind);

    // A topologically ordered surface node. Linked Mix branches refer to
    // earlier nodes; absent branches target the synthetic default Principled.
    // Value inputs reference MaterialGraphValueProgram sockets and retain
    // source graph identifiers for compatibility and diagnostics.
    struct MaterialGraphSurfaceNode {
        std::string nodeId;
        MaterialGraphSurfaceNodeKind kind =
            MaterialGraphSurfaceNodeKind::DefaultPrincipled;
        std::string operation;
        std::string operationSemanticId;
        unsigned int operationSchemaVersion = 1u;
        ArtifactCore::ArtifactArray<MaterialGraphSurfaceInput> valueInputs;
        ArtifactCore::ArtifactArray<MaterialGraphValueParameter> parameters;
        bool hasFactor = false;
        MaterialGraphSurfaceInput factor;
        unsigned int branchAIndex = 0u;
        unsigned int branchBIndex = 0u;
    };

    struct MaterialGraphSurfaceOutput {
        unsigned int surfaceNodeIndex = 0u;
        bool hasDisplacement = false;
        MaterialGraphSurfaceInput displacement;
        bool hasVolume = false;
        unsigned int volumeNodeIndex = 0u;
    };

    inline constexpr unsigned int MaterialGraphSurfaceProgramSchemaVersion = 4u;

    struct MaterialGraphSurfaceProgram {
        // Version 4 adds versioned backend-neutral surface operation contracts.
        unsigned int schemaVersion = MaterialGraphSurfaceProgramSchemaVersion;
        ArtifactCore::ArtifactArray<MaterialGraphSurfaceNode> nodes;
        MaterialGraphSurfaceOutput output;
    };

    struct MaterialGraphResult {
        bool ok = false;
        std::string error;
        // True when a reachable closure requires source-over blending even if
        // the owning material's base alpha mode is opaque.
        bool requiresTransparentPass = false;
        // Number of independently evaluated surface closures at Material Output.
        unsigned int closureCount = 1;
        // Global-scope helpers (functions). Splice before PSMain.
        std::string helperHlsl;
        // Fixed-capacity, node-scoped texture bindings. Asset IDs remain
        // outside shader source hashes; only resource slot count affects HLSL.
        std::array<MaterialGraphTextureResource,
                   MaxMaterialGraphTextureResources> textureResources{};
        unsigned int textureResourceCount = 0u;
        // Typed value operations and closure topology plus a versioned JSON
        // snapshot containing node parameters from the source graph.
        MaterialGraphValueProgram valueProgram;
        MaterialGraphSurfaceProgram surfaceProgram;
        std::string valueProgramJson;
        std::string surfaceProgramJson;
        // Backend-neutral typed payload without editor/source graph data.
        std::string typedProgramJson;
        // 64-bit FNV-1a over typedProgramJson; this fingerprints the IR bytes.
        std::string typedProgramHashHex;
        // Body statements. Splice inside the closure evaluator after samples.
        std::string blockHlsl;
        std::string hashHex;
    };

    struct MaterialGraphProgramDecodeResult {
        bool ok = false;
        std::string error;
        MaterialGraphValueProgram valueProgram;
        MaterialGraphSurfaceProgram surfaceProgram;
        std::string typedProgramHashHex;
    };

    // Decodes the backend-neutral schema emitted in MaterialGraphResult.
    // It validates typed socket references and topological indices without
    // requiring the source editor graph or a shader-language payload.
    MaterialGraphProgramDecodeResult decodeMaterialGraphProgramJson(
        const std::string& json);

    struct MaterialGraphLayout {
        std::string nodeId;
        float x = 0.0f;
        float y = 0.0f;
    };

    struct MaterialGraphLoadResult {
        bool ok = false;
        std::string error;
        std::vector<MaterialGraphLayout> layout;
    };

    class NodeGraph {
    public:
        std::vector<std::unique_ptr<ShaderNodeBase>> nodes;
        std::vector<std::unique_ptr<Link>> links;
        
        ShaderNodeBase* addNode(std::unique_ptr<ShaderNodeBase> node);
        void link(Pin* from, Pin* to);
        // Changes a Vector Math operation, preserving compatible sockets and
        // removing links to sockets that the new operation does not expose.
        bool setVectorMathOperation(VectorMathNode* node,
                                    VectorMathNode::Op operation);
        // Changes a 3D Mapping mode, keeping compatible named inputs and links.
        bool setMapping3DType(Mapping3DNode* node, Mapping3DNode::Type type);
        // Changes Separate Color output semantics while preserving positional
        // output links whose types remain compatible.
        bool setSeparateColorMode(SeparateColorNode* node,
                                  SeparateColorNode::Mode mode);
        // Changes Combine Color input semantics while preserving positional
        // input links and their saved default values.
        bool setCombineColorMode(CombineColorNode* node,
                                 CombineColorNode::Mode mode);
        // Removes the exact link. No-op when absent.
        bool unlink(Pin* from, Pin* to);
        // Removes whatever feeds the given input pin. No-op when free.
        void disconnectInput(Pin* toPin);
        // Removes the node and all links touching its pins.
        bool removeNode(ShaderNodeBase* node);
        
        // Generates the final concatenated HLSL text
        std::string compileHLSL() const;
        // Blender-style material compile. Never throws; on structural error
        // returns ok=false with a magenta-fallback block (still compilable).
        MaterialGraphResult compileMaterialGraph() const;
        // Versioned JSON round-trip (nodes + links + per-type params).
        // Layout (canvas positions) travels alongside, keyed by node id.
        std::string toJson(const std::vector<MaterialGraphLayout>& layout) const;
        // Replaces content on success; leaves the graph untouched on failure.
        MaterialGraphLoadResult fromJson(const std::string& json);
    private:
        std::vector<ShaderNodeBase*> getTopologicalOrder() const;
        Pin* getConnectedInput(Pin* toPin) const;
    };

} // namespace ShaderNode
} // namespace Artifact
