# ArtifactCore Milestones Backlog

**最終更新:** 2026-07-12

`ArtifactCore` 単体で空き時間に進めやすいよう、基盤ごとに小さめのマイルストーンへ分割したバックログ。

## Color / Image Processing

### C-IMG-1 Color Grading Foundation
- `ColorWheelsProcessor`
- `ColorCurves`
- `ColorGrader`
- 単体 API とサンプル適用経路の整理

### C-IMG-2 OpenCV Image Ops
- `ImageTransformCV`
- `ChromaKey`
- OpenCV ベースの変換処理の整理と再利用導線

### C-IMG-3 LUT / Color Utility Cleanup
- `ColorLUT`
- `ColorConversion`
- `AutoColorMatch`
- `ColorHarmonizer`
- 進捗: built-in LUT 名の列挙を追加し、UI/診断からの発見性を上げた
- 進捗: built-in LUT を LUTManager に一括登録できるようにした

## Video

### C-VID-1 Stabilizer Hardening
- `VideoStabilizer`
- `LiveStabilizer`
- `BatchStabilizer`
- API と結果確認導線の整理

### C-VID-2 Frame / Time Consistency
- `FramePosition`
- `FrameRange`
- `RationalTime`
- frame/time API の使い分け整理
- 進捗: `RationalTime::toFrameCount()` / `fromFrameCount()` を追加
- 進捗: `FrameRange::frameCount()` / `fromFrameCount()` / `durationRationalTime()` を追加
- 進捗: `TimeCode` と `AnimatableTransform3D` を新しい frame/time 変換 API に寄せた

### C-VID-3 Preview Quality Controls
- preview quality
- motion blur
- quality preset の整理

## Audio

### C-AUD-1 Mixer / Panner Core
- `AudioMixer`
- `AudioPanner`
- channel strip と基本ルーティング整理
- 進捗: mixer に bus 名一覧 / bus 検索 API を追加し、状態把握しやすくした
- 進捗: panning mode 名を表示できるようにした

### C-AUD-2 Device Layer Cleanup
- legacy `WASAPIDevice` residue cleanup
- `WASAPI(shared)` backend cleanup / `AudioRenderer` fallback selection
- `PortAudioDevice`
- device abstraction と fallback 動作整理

### C-AUD-3 Analysis / Waveform
- waveform
- level meter
- clock / segment / analysis API の整理

## Graphics / Creative Effects

### C-GFX-1 Creative Effect Base
- `CreativeEffect`
- `CreativeEffectManager`
- parameter 表現と effect stack 基盤の統一
- CPU reference / HLSL backend split
- CPU/HLSL diff test harness

### C-GFX-2 Creative Effect Pack ✅
- `Halftone` — ✅
- `Posterize` — ✅
- `Pixelate` — ✅
- `Mirror` — ✅
- `Kaleidoscope` — ✅
- `Fisheye` — ✅
- `Glitch` — ✅
- `OldTV` — ✅ (2026-06-24 build exclusion解除 + Factory登録)
- `TemporalFossil` — ✅
- `PigmentSeparation` — ✅
- `SurfaceMemory` — ✅
- `DepthMelt` — ✅
- `EdgeEcho` — ✅
- `LightPressure` — ✅
- 全14エフェクトのCPU reference実装完了（2026-06-24）

### C-GFX-3 Shader / Compute Utility Cleanup
- shader helper
- blend shader
- blur shader
- texture utility の整理

### C-GFX-4 Object Fracture / Shatter Effect
- shard generation
- debris emission
- collision / lifetime / dissolve
- CPU reference / GPU backend split

### C-SIM-1 Pyro Volume Simulation Core
- density / temperature / fuel / velocity の voxel field
- CPU reference solver / deterministic frame cache
- GPU compute backend / renderer snapshot contract
- 詳細は `MILESTONE_PYRO_VOLUME_SIMULATION_CORE_2026-06-27.md`

## Layer / Composition Core

### C-TXT-1 Text Style Foundation
- `TextStyle`
- `ParagraphStyle`
- alignment / tracking / leading の共通化
- font family resolution / fallback

### C-TXT-6 GPU Text Rendering / Japanese Shaping
- DX12 / Vulkan backend での日本語 text rendering
- glyph atlas / shaping / backend parity
- 詳細は `MILESTONE_GPU_TEXT_RENDERING_JA_2026-04-01.md`
- 実行メモは `MILESTONE_GPU_TEXT_RENDERING_JA_EXECUTION_2026-04-30.md`

### C-TXT-7 GPU Text Rendering WP-1 / GlyphAtlas
- GPU text backend の入口となる glyph atlas 構築
- `MILESTONE_PRIORITY_ROADMAP_2026-04-27.md` の WP-1 に対応する
- `C-TXT-6` の backend work を前倒しで支える

### Text Workstream Index
- `../docs/planned/MILESTONE_TEXT_WORKSTREAM_INDEX_2026-04-30.md`
- Text Animator と GPU Text の plan / execution をまとめる入口

### C-TXT-2 Text Layer Integration
- `ArtifactTextLayer` への style 適用
- property / serialization の受け皿

### C-LYR-1 Layer Serialization Cleanup
- layer JSON 保存
- type name / class name
- compatibility path の整理

### C-LYR-2 Composition / Layer Ownership
- composition-layer 関係
- insertion / move / duplication API
- dirty propagation の整理

### C-LYR-5 Parametric Composition Foundation
- `ParametricComposition`
- generic `Slot` model で Input / Output / Control / Event を表現できる reusable template surface
- 1 input / 1 output / RGBA の安全な first-step implementation
- instance override と cache key の deterministic 化
- 詳細は `MILESTONE_PARAMETRIC_COMPOSITION_2026-06-05.md`

### C-NLE-1 NLE Core Foundation
- `Sequence`
- `Track`
- `Clip`
- `Transition`
- `Marker`
- `Conform`
- `Proxy`
- `LinkingService`
- `NLEProjectStore`
- 進捗: typed model / in-memory store / serialization / link group 保存復元を実装
- 進捗: `SequenceEditor` 経由で linked move / trim / selection propagation を動かせるようにした
- 進捗: project diagnostics で invalid clip / orphan transition / broken link group を検出できるようにした

### C-LYR-3 Solid / Media / Text Layer Normalization
- `Solid`
- `Media`
- `Text`
- `Null`
- 各レイヤーの共通責務整理

### C-LYR-4 Source Abstraction Foundation
- `ISource`
- `FileSource`
- `GeneratedSource`
- source metadata / capability / relink 基盤
- layer 種別より source 中心へ寄せる準備

### C-LYR-6 Vector Source / Illustrator Import Contract
- vector source descriptor
- parsed import node tree
- preview-only / editable-partial / editable-success の import result
- unsupported feature report
- `.ai` / `.pdf` / `.eps` / `SVG` を app 側へ同じ contract で渡す基盤
- 詳細は `../docs/planned/MILESTONE_ILLUSTRATOR_FILE_IMPORT_2026-04-18.md`

## Render / Playback

### C-RND-1 Software Render Bridge
- software composition 向けの共通 effect 適用層
- layer から render backend への橋渡し

### C-RND-2 Render Graph / Cache Cleanup
- frame cache
- scheduler
- render path の責務分離

### C-RND-3 Playback Service Consistency
- playback context
- audio/video sync
- frame stepping の整理
- 進捗: `PlaybackClock` が typed `PlaybackClockStateChangedEvent` を `EventBus` に流せるようになった
- 進捗: `PlaybackClock::snapshot()` で transport 状態をまとめて取得できるようにした

## Architecture / Toolchain

### C-ARC-1 import std Rollout
- module 単位で `import std;` へ段階移行
- old include 塊の削減

### C-ARC-2 Module Naming Cleanup
- module 名とファイル名のズレ解消
- deprecated module の棚卸し

### C-ARC-3 Diagnostics / Test Utilities
- core 側の検証 API
-小さな test helper
- サンプルパイプラインの整備

### C-ARC-4 Internal Event System Foundation
- `EventBus`
- typed subscribe / publish / post
- UI thread bridge の前提になる queued delivery
- Qt 非依存の高速イベント基盤

### C-ARC-5 Deterministic Snapshot & Capability Contract
- render / playback / export / AI / audio の入力 state を snapshot で固定する
- backend capability を typed contract として公開する

### C-ARC-7 Core-native Diagnostics & Qt Boundary
- `ErrorContext` 付き `Result`
- Core-native `DiagnosticEvent` / `DiagnosticSnapshot` / `DiagnosticRecorder`
- Crash report parser と起動後Snapshot変換
- Qt Loggerへの明示Adapter
- 公開Core moduleのQt依存境界チェック
- 詳細は `CORE_NATIVE_DIAGNOSTICS_PLAN_2026-07-11.md`

### C-ARC-8 Core-native String / Encoding Boundary
- UTF-8／UTF-16変換契約
- Core-native split / join / trim / numeric parse
- Core-native path separator / relative-path safety boundary
- QString Adapterを境界へ隔離
- 詳細は `CORE_NATIVE_STRING_BOUNDARY_PLAN_2026-07-11.md`
- `MFR` / backend fallback / reproducible export の前提を作る

### C-ARC-6 Typed Background Task Runtime
- render / proxy / cache warm / analysis を共通の task runtime で扱う
- cancel / priority / progress / dependency を typed に整理する
- App 側の background job 管理とつなぐ

## Good Small Tasks

- `C-ARC-1 import std Rollout`
- `C-LYR-3 Solid / Media / Text Layer Normalization`
- `C-AUD-3 Analysis / Waveform`
- `C-GFX-2 Creative Effect Pack`
- `C-IMG-2 OpenCV Image Ops`
- `C-TXT-6 GPU Text Rendering / Japanese Shaping`
