# Shader Node System (Project Roadmap & Progress)

**最終更新:** 2026-12-04
**ステータス:** In Progress

このメモは初期ロードマップから現状へ更新したもの。詳細なR0〜R3の契約・評価状況は親repoの `docs/planned/MILESTONE_SHADER_GRAPH_RND_2026-11-13.md` と `docs/planned/MILESTONE_SHADER_GRAPH_R2_RUNTIME_PARITY_2026-11-15.md` を正とする。

## 🎯 プロジェクトの目的
Blenderの「Shader Node」やUnreal Engineの「Material Editor」に相当する、有向非巡回グラフ(DAG)ベースのマテリアル／シェーダー構築システムのコア基盤を作成する。
GUIエディタ上でユーザーが繋いだノード群から、リアルタイムで1つの巨大なHLSL/GLSLコード文字列を自動生成（コードジェネレート）し、JITコンパイルして描画に反映させるためのバックエンドアーキテクチャ。

## 📅 実装フェーズと進捗

### [x] フェーズ 1: コアデータ構造とコードジェネレータの作成 (完了)
*   UIを持たない純粋なC++のグラフデータ構造の実装。
*   `Node`, `Pin`, `Link`, `NodeGraph` などのクラス定義。
*   グラフから依存関係を解析し、HLSL文字列を組み立てるジェネレータのプロトタイプ作成。
*   **配置場所**: `ArtifactCore\include\ShaderNode`, `ArtifactCore\src\ShaderNode`
*   **モジュール名**: `Artifact.ShaderNode.Core`

### [~] フェーズ 2: 実行時コンパイル(JIT)との結合 (接続済み・検証中)
*   `ArtifactIRenderer` がマテリアルのgraph JSONを `MeshRenderer` へ渡し、既存Raster Principled PBRのHLSLへgraph helper/bodyをspliceする。
*   shader compile / PSO failure時のrollback、D3D12/Vulkan parity、production capture、cache churnは未検証。現段階は任意のshader全文を生成するJIT backendではない。

### [x] フェーズ 3: ノードエディタ(UI)の作成 (基本実装済み)
*   `ArtifactShaderGraphWidget` にノード追加・移動・結線・JSON import/exportの編集面がある。
*   選択中3D layerのマテリアルへgraph JSONを適用する。バックグラウンドcompile、Undo契約、save/reload、失敗表示と復旧の実動作は別途検証が必要。

### [~] フェーズ 4: 実用的なシェーダーノードの拡充 (部分実装)
*   Value/RGB、Image Texture、Noise/Voronoi、Checker/Gradient Texture、Math、Mix、Color Ramp、color conversion、Principled、Diffuse BSDF、Glossy BSDF、Glass BSDF、Holdout、Emission、Fresnel、Normal Map、Bumpなどを実装済み。2026-12-03にRGB `SeparateColor`（R/G/B/A scalar outputs）、Vector3 `Separate XYZ`（X/Y/Z scalar outputs）と `Combine XYZ`（3 scalar inputs）、Vector2 `Mapping`（scale/offset/Z rotation）、`Emission`、`Diffuse BSDF`、`Glossy BSDF`、`Glass BSDF`、`Holdout`のsurface closure、7種の`Gradient Texture`を追加。
*   Mapping 3D（Point/Texture/Vector/Normal、XYZ Euler rotation、Locationの動的表示）を追加。Holdoutはzero-input closureとしてzero alphaを返し、Rendererがopaque base materialでも既存transparent PSOを選ぶ。Mix Shaderのweighted alphaとsource-over背景合成はevaluation manifestで条件を定めたが、実画像では未検証。Holdoutの色付きtransmissionは対象外。既存Vector2 `Mapping`の保存形式と挙動は維持する。UV set選択・Image Texture slotごとの自動UV transform、より広いtyped conversionとclosure IR、backend failure rollback、ノードごとのBlender数値・画像parityは残課題。出力は固定MeshRenderer lighting evaluatorに限られ、一般closureや任意lighting graphではない。

## Blender-like flexibility: required output architecture (partially implemented)

Node coverage alone does not meet the requested flexibility. `PinType::Shader` remains a connection marker. `MaterialGraphResult` emits a versioned `MaterialGraphSurfaceProgram` for closure/Mix topology and a versioned `MaterialGraphValueProgram` for reachable value operations. The value program preserves stable node operation identifiers, typed input/output sockets, topological value links, explicit socket defaults, and each operation's parameter tree as typed JSON-pointer leaves (including array/object boundaries). Surface and displacement operands can refer to value-node indices. `surfaceProgramJson` embeds the canonical source graph for compatibility and editing; `typedProgramJson` is a standalone schema-4 Value+Surface payload without source-graph or HLSL text. Schema 2 records known value meaning and coordinate space for Geometry, Texture Coordinate, Normal Map, and Bump outputs, plus world-normal requirements and consumer normalization policy for normal inputs. Schema 3 adds a compile-time Core value-operation registry: each stable node operation ID maps to a backend-neutral semantic ID and an independently versioned operation contract. Schema 4 adds the corresponding registry for Principled, Diffuse, Glossy, Glass, Holdout, Emission, Mix, and synthetic default Principled surface operations. The payload records the semantic ID and operation version for both value and surface nodes. Schema-1 and schema-2 payloads remain decodable with legacy version-1 operation contracts; schema 3 remains readable with its value operation identities and legacy surface kinds. `typedProgramHashHex` is FNV-1a over the compact typed JSON bytes, so it fingerprints the serialized IR payload and is not a cryptographic or implementation-semantics hash. `decodeMaterialGraphProgramJson()` reconstructs parameter trees and validates program and operation schema versions, operation identity, parameter leaves and Object/Array parent hierarchy, contiguous array indices, typed operation parameters and socket declarations against the registered Core node factory, semantic records, socket defaults, semantic link compatibility, topological value links, surface/Mix references, output and displacement references, and Volume support. Unknown identifiers, unsupported operation versions, and closure-only IDs are rejected in the value program. The registries are static Core contracts, not dynamic node/plugin registration APIs; Core node classes still provide the authoritative parameter and socket schemas. The decoder does not yet evaluate the graph. The HLSL adapter still reads `NodeGraph` and lowers into the fixed `MeshRenderer` evaluator; no renderer/backend consumes the decoded program. Resource contracts, semantics for most value families, and node-semantic fallback behavior remain incomplete. The current path supports reachable Principled, Diffuse, Glossy, Glass, Holdout, Emission, and implicit default Principled leaves. Holdout contributes zero alpha and requests the existing source-over transparent pass even when the base material is opaque. Its behavior is an uncolored cutout, not tinted scene transmission. Glass samples the environment in a refracted direction but not scene color behind the mesh. Diffuse uses Lambert at zero roughness and the renderer's Oren-Nayar rough-diffuse path above zero. Glossy maps Color to a metallic GGX reflection, with optional anisotropy. Material Output selects a unique active output when several exist. Other closure kinds, an independent backend evaluator, runtime rendering, and Blender image parity remain unverified.

The next architecture milestone must preserve shader meaning through output and backend evaluation:

1. Complete the `MaterialGraphValueProgram` and `MaterialGraphSurfaceProgram` into a typed, serializable value-expression/closure representation whose operation parameter schemas and semantic defaults are explicit and independent of HLSL text and Diligent objects. Schema 2 records a first spatial-meaning slice for known Geometry, UV, Normal Map, and Bump values and rejects known incompatible normal-space links; schema 1 remains readable with generic semantics. Schema 3 adds versioned backend-neutral semantic IDs for Core value operations; schema 4 adds versioned surface-operation identities while preserving schema-1/2/3 decoding. A dynamic extension registry, backend consumer, semantics for most operations, resource contracts, and backend-neutral node-default contracts are still absent.
2. Extend the current weighted Principled/Diffuse/Glossy/Glass/Emission path to additional closure kinds only when their individual lighting or alpha-compositing semantics can be represented and verified. Keep each branch independently evaluated instead of interpolating PBR parameters; represent Holdout as zero coverage in the typed closure contract.
3. Make `Material Output` consume a typed surface result, with displacement and future volume outputs represented separately. Preserve unique active-output selection and reject unsupported closure links with stable diagnostics.
4. Place backend code generation and lighting evaluation behind the renderer integration boundary. Keep the current fixed-PBR path available as a compatibility route while the closure evaluator is introduced; do not make Core graph types depend on Diligent handles or shader-language source strings.
5. Establish semantic fixtures for single Principled, Diffuse, Glossy, Glass, Emission, Holdout, weighted surface branches, normal/displacement routing, resource sampling, serialization migration, and failure recovery. Validate compiler output and rendered results on each supported backend before claiming parity.

Exit criteria are a closure-preserving graph through JSON save/reload, node editing, compilation, and final rendered output; weighted lighting and alpha branches evaluated with their own semantics; and verified D3D12/Vulkan behavior with measured compile/cache and steady-state allocation costs. Current closure implementations are source slices and do not satisfy this milestone.

### 次の評価段階

*   R&Dのplanned packed MetallicRoughness fixtureで、`B -> Metallic` と `G -> Roughness` のJSON load/lowering/save-reloadを確認する。
*   `experiments/ShaderGraphLab/holdout_bsdf_evaluation_manifest.json` の直接HoldoutとMix Shader alpha contractを実行前計画とし、5回のbaseline取得後にVulkanのRGBA32F/source-over評価、続いてD3D12 parityを確認する。Manifest作成後だが、現時点では未capture・未検証。
*   explicit test/build permission後にVulkan captureを行い、続いてD3D12との比較、Production Preview/final、性能・hot-path allocationを測る。
*   Source実装だけでCore promotionやBlender parityを宣言しない。

---
*※このファイルはAIと開発者がプロジェクトの文脈とゴールを思い出すためのメモです。次のステップに着手する際はフェーズ2から進めてください。*
