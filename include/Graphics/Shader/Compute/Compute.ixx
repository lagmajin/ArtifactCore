module;
#include <functional>
#include <string>
#include <utility>
#include <vector>
// RefCntAutoPtr.hpp intentionally NOT included here (MSVC 14.51 C1116 workaround)
#include <DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/Sampler.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/Shader.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/Texture.h>
#include "../../../Define/DllExportMacro.hpp"

export module Graphics.Compute;

import Graphics.GPUcomputeContext;

export namespace ArtifactCore
{
 using namespace Diligent;

 struct ComputePipelineDesc
 {
  const char* name = "ComputePipeline";
  const char* shaderSource = nullptr;
  const char* entryPoint = "CSMain";
  SHADER_SOURCE_LANGUAGE sourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
  SHADER_COMPILER shaderCompiler = SHADER_COMPILER_DEFAULT;
  ShaderVersion hlslVersion = {};
  const ShaderResourceVariableDesc* variables = nullptr;
  Uint32 variableCount = 0;
  SHADER_RESOURCE_VARIABLE_TYPE defaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
  // Optional Diligent pipeline-state cache (accelerates driver-side PSO
  // creation; null keeps the previous behavior). Backends without cache
  // support ignore it.
  IPipelineStateCache* psoCache = nullptr;
  // Opt-in shader hot reload (development only). When non-null and shader
  // hot reload is enabled (ARTIFACT_SHADER_HOT_RELOAD=1), the executor is
  // registered under this file name: at build() time an existing
  // <ARTIFACT_SHADER_HOT_RELOAD_DIR>/<hotReloadFileName> overrides the
  // embedded shaderSource, and later edits are recompiled and swapped in
  // at the next set*/dispatch() boundary (see reloadShaderFromFile). Null (default)
  // keeps the previous behavior exactly. Contract: the owner must rebind
  // its dynamic resources on every dispatch (the common pattern for these
  // executors); static-variable bindings made through set*() are recorded
  // and replayed onto the reloaded pipeline. desc.variables must outlive
  // the executor, as it already must for the initial build call sites.
  const char* hotReloadFileName = nullptr;
 };

 class LIBRARY_DLL_API ComputeExecutor
 {
 public:
  explicit ComputeExecutor(GpuContext& context);
  ~ComputeExecutor();

  bool build(const ComputePipelineDesc& desc);
  bool createShaderResourceBinding(bool initializeStaticResources = true);

  bool setBuffer(const char* name, IBuffer* buffer);
  bool setBufferView(const char* name, IBufferView* view);
  bool setTextureView(const char* name, ITextureView* view);
  bool setSampler(const char* name, ISampler* sampler);

  void dispatch(IDeviceContext* pContext,
   const DispatchComputeAttribs& attribs,
   RESOURCE_STATE_TRANSITION_MODE transitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

  static DispatchComputeAttribs makeDispatchAttribs(
   Uint32 width,
   Uint32 height = 1,
   Uint32 depth = 1,
   Uint32 threadsX = 64,
   Uint32 threadsY = 1,
   Uint32 threadsZ = 1);

  bool ready() const;
  IPipelineState* pipelineState() const;
  IShaderResourceBinding* shaderResourceBinding() const;

  // Compiles newSource into a pending pipeline and marks it for
  // application at the next set*/dispatch() boundary. On any failure the
  // current pipeline stays untouched and false is returned. Only called
  // by the shader hot-reload registry (reloadShaderFromFile); executors
  // without hotReloadFileName always return false.
  bool prepareShaderReload(const std::string& newSource);

 private:
  // Applies a pending hot-reloaded pipeline at a render-thread boundary
  // (first set*() or dispatch() after prepareShaderReload()). Inline cost
  // is a single atomic load when nothing is pending.
  void applyPendingShaderReload();

  // hotReloadKind tags the resource type (0=buffer, 1=buffer view,
  // 2=texture view, 3=sampler, -1=untracked) so static-variable bindings
  // can be replayed after a hot reload; only the set*() wrappers pass it.
  template <typename ResourceT>
  bool setResource(const char* name, ResourceT* resource, int hotReloadKind = -1);

  GpuContext& context_;
  class Impl;
  Impl* pImpl_ = nullptr;
 };

 // ─── Shader hot reload (development only, opt-in) ──────────────────────
 // Enabled only when ARTIFACT_SHADER_HOT_RELOAD=1 at startup. The optional
 // ARTIFACT_SHADER_HOT_RELOAD_DIR selects the override directory (default:
 // shader-hot-reload/ next to the executable). These functions are the
 // registry surface used by the Artifact-side QFileSystemWatcher owner
 // (ShaderManager); when disabled they are inert no-ops.
 bool LIBRARY_DLL_API shaderHotReloadEnabled();
 std::string LIBRARY_DLL_API shaderHotReloadDirectory();
 std::vector<std::string> LIBRARY_DLL_API shaderHotReloadWatchedFiles();
 bool LIBRARY_DLL_API reloadShaderFromFile(const std::string& path);
 // File-based command channel for external drivers (e.g. an AI desktop
 // app): scans commandsDir (default: <shaderHotReloadDirectory>/commands)
 // for req-<id>.json requests, executes them, writes res-<id>.json, and
 // consumes the request files. Actions: "status", "reloadShader" (with
 // "file"), "reloadAllShaders". Returns true if any request was handled.
 // Inert when hot reload is disabled.
 bool LIBRARY_DLL_API processShaderHotReloadCommands(const std::string& commandsDir);
 // App-layer actions for the command channel (e.g. OFX plugin rescan,
 // owned by the Artifact app layer). The handler returns handled=false
 // for actions it does not own; the processor then reports the action as
 // unknown. Registration is process-lifetime; pass an empty handler to
 // clear it. Execution stays gated by shaderHotReloadEnabled().
 struct ShaderHotReloadActionResult
 {
  bool handled = false;
  bool ok = false;
  std::string message;
 };
 using ShaderHotReloadActionHandler =
     std::function<ShaderHotReloadActionResult(const std::string& action)>;
 void LIBRARY_DLL_API setShaderHotReloadActionHandler(ShaderHotReloadActionHandler handler);
}
