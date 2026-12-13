module;
#include <algorithm>
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include <RenderDevice.h>
#include <DiligentCore/Common/interface/RefCntAutoPtr.hpp>
#include <DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/Shader.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h>
#include <DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h>
#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

module Graphics.Compute;

namespace ArtifactCore
{
 using namespace Diligent;

 struct ComputeExecutor::Impl
 {
  RefCntAutoPtr<IShader>               pComputeShader_;
  RefCntAutoPtr<IPipelineState>        pPSO_;
  RefCntAutoPtr<IShaderResourceBinding> pSRB_;

  // Hot reload state (only populated when the desc opted in via
  // hotReloadFileName and ARTIFACT_SHADER_HOT_RELOAD=1; empty otherwise).
  // A reloaded pipeline is compiled into the pending* slots by the
  // watcher thread and only becomes current inside dispatch(), so the
  // render thread never observes a half-swapped pipeline.
  struct StaticBinding
  {
   std::string name;
   void* object = nullptr; // AddRef'd IObject*
   int kind = -1;          // 0=buffer, 1=buffer view, 2=texture view, 3=sampler
  };
  ComputePipelineDesc desc_{};
  std::string embeddedSource_;
  std::string overrideSource_;
  std::string hotReloadFileName_;
  bool initializeStaticResources_ = true;
  std::vector<StaticBinding> staticBindings_;
  RefCntAutoPtr<IShader>               pendingShader_;
  RefCntAutoPtr<IPipelineState>        pendingPSO_;
  RefCntAutoPtr<IShaderResourceBinding> pendingSRB_;
  std::atomic<bool> hasPending_{false};
  std::mutex pendingMutex_;

  ~Impl()
  {
   for (auto& binding : staticBindings_)
   {
    if (binding.object != nullptr)
     static_cast<IObject*>(binding.object)->Release();
   }
  }
 };

 namespace
 {
  struct ShaderHotReloadEntry
  {
   ComputeExecutor* executor = nullptr;
   std::string fileName;
   std::string contentHash; // SHA-256 hex of the source currently in use
  };

  // Function-local statics: process-lifetime registry for the dev-only
  // shader hot reload. Guarded by its mutex; reloadShaderFromFile holds
  // it across prepareShaderReload() so an executor cannot be destroyed
  // (its destructor unregisters under the same mutex) mid-reload.
  std::vector<ShaderHotReloadEntry>& shaderHotReloadRegistry()
  {
   static std::vector<ShaderHotReloadEntry> registry;
   return registry;
  }

  std::mutex& shaderHotReloadRegistryMutex()
  {
   static std::mutex mutex;
   return mutex;
  }

  ShaderHotReloadActionHandler& shaderHotReloadActionHandlerSlot()
  {
   static ShaderHotReloadActionHandler handler;
   return handler;
  }

  std::string shaderSourceHash(const std::string& source)
  {
   const QByteArray hash = QCryptographicHash::hash(
       QByteArray(source.data(), static_cast<qsizetype>(source.size())),
       QCryptographicHash::Sha256);
   return QString::fromLatin1(hash.toHex()).toStdString();
  }

  bool readShaderFile(const std::string& path, std::string& outSource)
  {
   QFile file(QString::fromStdString(path));
   if (!file.open(QIODevice::ReadOnly))
    return false;
   const QByteArray data = file.readAll();
   outSource.assign(data.constData(), static_cast<size_t>(data.size()));
   return true;
  }

  // Shared pipeline construction for build() and hot reload. On failure
  // the out parameters stay untouched so callers can keep the old pipeline.
  bool createComputePipeline(IRenderDevice* device,
                             const ComputePipelineDesc& desc,
                             const std::string& source,
                             RefCntAutoPtr<IShader>& outShader,
                             RefCntAutoPtr<IPipelineState>& outPSO)
  {
   if (device == nullptr)
    return false;

   ShaderCreateInfo shaderCI;
   shaderCI.Desc.Name = desc.name;
   shaderCI.Desc.ShaderType = SHADER_TYPE_COMPUTE;
   shaderCI.EntryPoint = desc.entryPoint;
   shaderCI.Source = source.c_str();
   shaderCI.SourceLength = static_cast<Uint32>(source.size());
   shaderCI.SourceLanguage = desc.sourceLanguage;
   shaderCI.ShaderCompiler = desc.shaderCompiler;
   shaderCI.HLSLVersion = desc.hlslVersion;

   RefCntAutoPtr<IShader> shader;
   device->CreateShader(shaderCI, &shader);
   if (shader == nullptr)
   {
    qWarning() << "ComputeExecutor: shader compilation failed for" << (desc.name ? desc.name : "(unnamed)");
    return false;
   }

   ComputePipelineStateCreateInfo psoCI;
   psoCI.PSODesc.Name = desc.name;
   psoCI.PSODesc.PipelineType = PIPELINE_TYPE_COMPUTE;
   psoCI.pCS = shader;
   psoCI.pPSOCache = desc.psoCache;
   psoCI.PSODesc.ResourceLayout.DefaultVariableType = desc.defaultVariableType;
   psoCI.PSODesc.ResourceLayout.Variables = desc.variables;
   psoCI.PSODesc.ResourceLayout.NumVariables = desc.variableCount;

   RefCntAutoPtr<IPipelineState> pso;
   device->CreateComputePipelineState(psoCI, &pso);
   if (pso == nullptr)
   {
    qWarning() << "ComputeExecutor: failed to create compute PSO for" << (desc.name ? desc.name : "(unnamed)");
    return false;
   }

   outShader = shader;
   outPSO = pso;
   return true;
  }

 } // namespace

 bool shaderHotReloadEnabled()
 {
  static const bool enabled = [] {
   const QString value = qEnvironmentVariable("ARTIFACT_SHADER_HOT_RELOAD");
   return value == QStringLiteral("1") || value.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
  }();
  return enabled;
 }

 std::string shaderHotReloadDirectory()
 {
  static const std::string directory = [] {
   QString dir = qEnvironmentVariable("ARTIFACT_SHADER_HOT_RELOAD_DIR");
   if (dir.isEmpty() && QCoreApplication::instance() != nullptr)
    dir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("shader-hot-reload"));
   return dir.toStdString();
  }();
  return directory;
 }

 std::vector<std::string> shaderHotReloadWatchedFiles()
 {
  std::vector<std::string> files;
  if (!shaderHotReloadEnabled())
   return files;
  const std::string dir = shaderHotReloadDirectory();
  std::lock_guard lock(shaderHotReloadRegistryMutex());
  for (const auto& entry : shaderHotReloadRegistry())
  {
   const std::string path = QDir(QString::fromStdString(dir)).filePath(QString::fromStdString(entry.fileName)).toStdString();
   if (std::find(files.begin(), files.end(), path) == files.end())
    files.push_back(path);
  }
  return files;
 }

 bool reloadShaderFromFile(const std::string& path)
 {
  if (!shaderHotReloadEnabled())
   return false;
  std::string source;
  if (!readShaderFile(path, source))
   return false;
  const std::string hash = shaderSourceHash(source);
  const std::string fileName = QFileInfo(QString::fromStdString(path)).fileName().toStdString();

  bool reloaded = false;
  std::lock_guard lock(shaderHotReloadRegistryMutex());
  for (auto& entry : shaderHotReloadRegistry())
  {
   if (entry.fileName != fileName || entry.contentHash == hash || entry.executor == nullptr)
    continue;
   entry.contentHash = hash;
   reloaded = entry.executor->prepareShaderReload(source) || reloaded;
  }
  return reloaded;
 }

 void setShaderHotReloadActionHandler(ShaderHotReloadActionHandler handler)
 {
  std::lock_guard lock(shaderHotReloadRegistryMutex());
  shaderHotReloadActionHandlerSlot() = std::move(handler);
 }

 bool processShaderHotReloadCommands(const std::string& commandsDirArg)
 {
  if (!shaderHotReloadEnabled())
   return false;

  const QString hotDir = QString::fromStdString(shaderHotReloadDirectory());
  const QString commandsDir = commandsDirArg.empty()
      ? QDir(hotDir).filePath(QStringLiteral("commands"))
      : QString::fromStdString(commandsDirArg);
  const QString resolvedHotDir = commandsDirArg.empty()
      ? hotDir
      : QFileInfo(commandsDir).absolutePath();

  QDir dir(commandsDir);
  if (!dir.exists())
   return false;

  const auto sanitizeId = [](const QString& raw) {
   QString id;
   id.reserve(raw.size());
   for (const QChar ch : raw)
    id += (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_'))
        ? ch
        : QLatin1Char('_');
   return id.isEmpty() ? QStringLiteral("unknown") : id;
  };

  bool processedAny = false;
  for (const QString& name : dir.entryList(QStringList{QStringLiteral("req-*.json")}, QDir::Files, QDir::Name))
  {
   const QString requestPath = dir.filePath(name);
   std::string content;
   if (!readShaderFile(requestPath.toStdString(), content))
    continue; // writer may still be flushing; a later change retries

   // req-<id>.json -> <id> (sanitized; also used for the result file name)
   QString id = sanitizeId(name.mid(4, name.size() - 4 - 5));

   QJsonObject result;
   result.insert(QStringLiteral("id"), id);
   QJsonParseError parseError;
   const QJsonDocument doc = QJsonDocument::fromJson(
       QByteArray(content.data(), static_cast<qsizetype>(content.size())), &parseError);
   if (doc.isNull() || !doc.isObject())
   {
    result.insert(QStringLiteral("ok"), false);
    result.insert(QStringLiteral("error"),
                  QStringLiteral("invalid JSON: %1").arg(parseError.errorString()));
   }
   else
   {
    const QJsonObject request = doc.object();
    if (request.value(QStringLiteral("id")).isString())
     id = sanitizeId(request.value(QStringLiteral("id")).toString());
    result.insert(QStringLiteral("id"), id);
    const QString action = request.value(QStringLiteral("action")).toString();
    result.insert(QStringLiteral("action"), action);

    if (action == QStringLiteral("status"))
    {
     QJsonArray files;
     for (const std::string& file : shaderHotReloadWatchedFiles())
      files.append(QString::fromStdString(file));
     result.insert(QStringLiteral("ok"), true);
     result.insert(QStringLiteral("enabled"), true);
     result.insert(QStringLiteral("directory"), resolvedHotDir);
     result.insert(QStringLiteral("commandsDirectory"), commandsDir);
     result.insert(QStringLiteral("watchedFiles"), files);
    }
    else if (action == QStringLiteral("reloadShader"))
    {
     const QString file = request.value(QStringLiteral("file")).toString();
     if (file.isEmpty())
     {
      result.insert(QStringLiteral("ok"), false);
      result.insert(QStringLiteral("error"), QStringLiteral("file is required"));
     }
     else
     {
      const QString path = QFileInfo(file).isAbsolute()
          ? file
          : QDir(resolvedHotDir).filePath(file);
      if (!QFileInfo(path).exists())
      {
       result.insert(QStringLiteral("ok"), false);
       result.insert(QStringLiteral("error"), QStringLiteral("shader file not found: %1").arg(path));
      }
      else
      {
       const bool reloaded = reloadShaderFromFile(path.toStdString());
       result.insert(QStringLiteral("ok"), true);
       result.insert(QStringLiteral("file"), path);
       result.insert(QStringLiteral("reloaded"), reloaded);
       result.insert(QStringLiteral("message"), reloaded
           ? QStringLiteral("reloaded; applies at the next set/dispatch")
           : QStringLiteral("no change or not registered (see status)"));
      }
     }
    }
    else if (action == QStringLiteral("reloadAllShaders"))
    {
     int reloadedCount = 0;
     for (const std::string& file : shaderHotReloadWatchedFiles())
     {
      if (reloadShaderFromFile(file))
       ++reloadedCount;
     }
     result.insert(QStringLiteral("ok"), true);
     result.insert(QStringLiteral("reloadedCount"), reloadedCount);
    }
    else
    {
     bool handled = false;
     ShaderHotReloadActionHandler handler;
     {
      std::lock_guard lock(shaderHotReloadRegistryMutex());
      handler = shaderHotReloadActionHandlerSlot();
     }
     if (handler)
     {
      const ShaderHotReloadActionResult actionResult = handler(action.toStdString());
      handled = actionResult.handled;
      if (actionResult.handled)
      {
       result.insert(QStringLiteral("ok"), actionResult.ok);
       if (!actionResult.message.empty())
        result.insert(QStringLiteral("message"), QString::fromStdString(actionResult.message));
      }
     }
     if (!handled)
     {
      result.insert(QStringLiteral("ok"), false);
      result.insert(QStringLiteral("error"), QStringLiteral("unknown action: %1").arg(action));
     }
    }
   }

   const QString resultPath = dir.filePath(QStringLiteral("res-%1.json").arg(id));
   QFile resultFile(resultPath);
   if (resultFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
   {
    resultFile.write(QJsonDocument(result).toJson(QJsonDocument::Compact));
    resultFile.close();
   }
   QFile::remove(requestPath); // consume even on error results
   processedAny = true;
  }
  return processedAny;
 }

 template <typename ResourceT>
 bool ComputeExecutor::setResource(const char* name, ResourceT* resource, int hotReloadKind)
 {
  // Swap before binding so this frame's writes land in the new SRB.
  applyPendingShaderReload();
  if (name == nullptr || resource == nullptr || pImpl_->pPSO_ == nullptr)
   return false;

  if (auto* staticVar = pImpl_->pPSO_->GetStaticVariableByName(SHADER_TYPE_COMPUTE, name))
  {
   staticVar->Set(resource);
   // Record static bindings (hot-reloadable executors only) so they can
   // be replayed onto the reloaded pipeline; dynamic bindings are the
   // owner's per-dispatch responsibility by contract.
   if (hotReloadKind >= 0 && !pImpl_->hotReloadFileName_.empty())
   {
    // prepareShaderReload() snapshots this list on the watcher thread.
    std::lock_guard lock(pImpl_->pendingMutex_);
    bool replaced = false;
    for (auto& binding : pImpl_->staticBindings_)
    {
     if (binding.kind != hotReloadKind || binding.name != name)
      continue;
     if (binding.object != static_cast<void*>(resource))
     {
      static_cast<IObject*>(binding.object)->Release();
      static_cast<IObject*>(static_cast<void*>(resource))->AddRef();
      binding.object = static_cast<void*>(resource);
     }
     replaced = true;
     break;
    }
    if (!replaced)
    {
     static_cast<IObject*>(static_cast<void*>(resource))->AddRef();
     pImpl_->staticBindings_.push_back(
         Impl::StaticBinding{std::string(name), static_cast<void*>(resource), hotReloadKind});
    }
   }
   return true;
  }

  if (pImpl_->pSRB_ != nullptr)
  {
   if (auto* var = pImpl_->pSRB_->GetVariableByName(SHADER_TYPE_COMPUTE, name))
   {
    var->Set(resource);
    return true;
   }
  }

  return false;
 }

 ComputeExecutor::ComputeExecutor(GpuContext& context)
  : context_(context), pImpl_(new Impl())
 {
 }

 ComputeExecutor::~ComputeExecutor()
 {
  {
   std::lock_guard lock(shaderHotReloadRegistryMutex());
   auto& registry = shaderHotReloadRegistry();
   registry.erase(std::remove_if(registry.begin(), registry.end(),
                                 [this](const ShaderHotReloadEntry& entry) { return entry.executor == this; }),
                  registry.end());
  }
  delete pImpl_;
 }

 bool ComputeExecutor::build(const ComputePipelineDesc& desc)
 {
  auto pDevice = context_.RenderDevice();
  if (pDevice == nullptr || desc.shaderSource == nullptr)
   return false;

  // Hot-reload opt-in: an override file in the hot-reload directory wins
  // over the embedded source already at startup; otherwise the embedded
  // source is used exactly as before.
  const bool hotReloadOptIn = shaderHotReloadEnabled() &&
                              desc.hotReloadFileName != nullptr &&
                              desc.hotReloadFileName[0] != '\0';
  std::string effectiveSource = desc.shaderSource;
  if (hotReloadOptIn)
  {
   const std::string overridePath = QDir(QString::fromStdString(shaderHotReloadDirectory()))
                                        .filePath(QString::fromLatin1(desc.hotReloadFileName))
                                        .toStdString();
   std::string overrideSource;
   if (readShaderFile(overridePath, overrideSource))
    effectiveSource = overrideSource;
  }

  RefCntAutoPtr<IShader> shader;
  RefCntAutoPtr<IPipelineState> pso;
  if (!createComputePipeline(pDevice, desc, effectiveSource, shader, pso))
   return false;

  pImpl_->pComputeShader_ = shader;
  pImpl_->pPSO_ = pso;
  pImpl_->pSRB_ = nullptr;

  pImpl_->desc_ = desc;
  pImpl_->embeddedSource_ = desc.shaderSource;
  pImpl_->overrideSource_ = effectiveSource;
  pImpl_->hotReloadFileName_ = hotReloadOptIn ? desc.hotReloadFileName : "";
  {
   std::lock_guard lock(pImpl_->pendingMutex_);
   pImpl_->pendingShader_ = nullptr;
   pImpl_->pendingPSO_ = nullptr;
   pImpl_->pendingSRB_ = nullptr;
   pImpl_->hasPending_.store(false, std::memory_order_release);
   for (auto& binding : pImpl_->staticBindings_)
   {
    if (binding.object != nullptr)
     static_cast<IObject*>(binding.object)->Release();
   }
   pImpl_->staticBindings_.clear();
  }

  if (hotReloadOptIn)
  {
   const std::string hash = shaderSourceHash(effectiveSource);
   std::lock_guard lock(shaderHotReloadRegistryMutex());
   auto& registry = shaderHotReloadRegistry();
   bool replaced = false;
   for (auto& entry : registry)
   {
    if (entry.executor == this)
    {
     entry.fileName = desc.hotReloadFileName;
     entry.contentHash = hash;
     replaced = true;
     break;
    }
   }
   if (!replaced)
    registry.push_back(ShaderHotReloadEntry{this, desc.hotReloadFileName, hash});
  }
  return true;
 }

 bool ComputeExecutor::prepareShaderReload(const std::string& newSource)
 {
  if (pImpl_->hotReloadFileName_.empty())
   return false;
  auto* device = context_.RenderDevice();
  if (device == nullptr)
   return false;

  // Snapshot under the pending mutex: setResource() may record bindings
  // on the render thread while the watcher thread recompiles here.
  ComputePipelineDesc descSnapshot;
  std::vector<Impl::StaticBinding> bindingsSnapshot;
  bool initializeStaticResources = true;
  {
   std::lock_guard lock(pImpl_->pendingMutex_);
   descSnapshot = pImpl_->desc_;
   bindingsSnapshot = pImpl_->staticBindings_;
   initializeStaticResources = pImpl_->initializeStaticResources_;
  }
  if (descSnapshot.shaderSource == nullptr)
   return false;

  RefCntAutoPtr<IShader> shader;
  RefCntAutoPtr<IPipelineState> pso;
  if (!createComputePipeline(device, descSnapshot, newSource, shader, pso))
   return false; // keep the current pipeline untouched on compile errors

  RefCntAutoPtr<IShaderResourceBinding> srb;
  pso->CreateShaderResourceBinding(&srb, initializeStaticResources);
  if (srb == nullptr)
   return false;

  for (const auto& binding : bindingsSnapshot)
  {
   auto* var = pso->GetStaticVariableByName(SHADER_TYPE_COMPUTE, binding.name.c_str());
   if (var == nullptr)
    continue;
   switch (binding.kind)
   {
    case 0: var->Set(static_cast<IBuffer*>(binding.object)); break;
    case 1: var->Set(static_cast<IBufferView*>(binding.object)); break;
    case 2: var->Set(static_cast<ITextureView*>(binding.object)); break;
    case 3: var->Set(static_cast<ISampler*>(binding.object)); break;
    default: break;
   }
  }

  {
   std::lock_guard lock(pImpl_->pendingMutex_);
   pImpl_->pendingShader_ = shader;
   pImpl_->pendingPSO_ = pso;
   pImpl_->pendingSRB_ = srb;
   pImpl_->overrideSource_ = newSource;
  }
  pImpl_->hasPending_.store(true, std::memory_order_release);
  return true;
 }

 void ComputeExecutor::applyPendingShaderReload()
 {
  if (!pImpl_->hasPending_.load(std::memory_order_acquire))
   return;
  std::lock_guard lock(pImpl_->pendingMutex_);
  if (pImpl_->pendingPSO_ != nullptr)
  {
   pImpl_->pComputeShader_ = pImpl_->pendingShader_;
   pImpl_->pPSO_ = pImpl_->pendingPSO_;
   pImpl_->pSRB_ = pImpl_->pendingSRB_;
  }
  pImpl_->pendingShader_ = nullptr;
  pImpl_->pendingPSO_ = nullptr;
  pImpl_->pendingSRB_ = nullptr;
  pImpl_->hasPending_.store(false, std::memory_order_release);
 }

 bool ComputeExecutor::createShaderResourceBinding(bool initializeStaticResources)
 {
  applyPendingShaderReload();
  if (pImpl_->pPSO_ == nullptr)
   return false;

  pImpl_->initializeStaticResources_ = initializeStaticResources;
  pImpl_->pSRB_ = nullptr;
  pImpl_->pPSO_->CreateShaderResourceBinding(&pImpl_->pSRB_, initializeStaticResources);
  return pImpl_->pSRB_ != nullptr;
 }

bool ComputeExecutor::setBuffer(const char* name, IBuffer* buffer)
{
 return setResource(name, buffer, 0);
}

bool ComputeExecutor::setBufferView(const char* name, IBufferView* view)
{
 return setResource(name, view, 1);
}

bool ComputeExecutor::setTextureView(const char* name, ITextureView* view)
{
 return setResource(name, view, 2);
}

 bool ComputeExecutor::setSampler(const char* name, ISampler* sampler)
 {
  return setResource(name, sampler, 3);
 }

 void ComputeExecutor::dispatch(IDeviceContext* pContext,
  const DispatchComputeAttribs& attribs,
  RESOURCE_STATE_TRANSITION_MODE transitionMode)
 {
  // Apply a hot-reloaded pipeline only at this dispatch boundary, so a
  // watcher-thread compile can never swap objects mid-frame.
  applyPendingShaderReload();

  if (pContext == nullptr || pImpl_->pPSO_ == nullptr || pImpl_->pSRB_ == nullptr)
   return;

  pContext->SetPipelineState(pImpl_->pPSO_);
  pContext->CommitShaderResources(pImpl_->pSRB_, transitionMode);
  pContext->DispatchCompute(attribs);
 }

 DispatchComputeAttribs ComputeExecutor::makeDispatchAttribs(
  Uint32 width,
  Uint32 height,
  Uint32 depth,
  Uint32 threadsX,
  Uint32 threadsY,
  Uint32 threadsZ)
 {
  DispatchComputeAttribs attribs;
  attribs.ThreadGroupCountX = (width + threadsX - 1) / threadsX;
  attribs.ThreadGroupCountY = (height + threadsY - 1) / threadsY;
  attribs.ThreadGroupCountZ = (depth + threadsZ - 1) / threadsZ;
  return attribs;
 }

 bool ComputeExecutor::ready() const
 {
  return pImpl_->pPSO_ != nullptr && pImpl_->pSRB_ != nullptr;
 }

 IPipelineState* ComputeExecutor::pipelineState() const
 {
  return pImpl_->pPSO_;
 }

 IShaderResourceBinding* ComputeExecutor::shaderResourceBinding() const
 {
  return pImpl_->pSRB_;
 }
}

