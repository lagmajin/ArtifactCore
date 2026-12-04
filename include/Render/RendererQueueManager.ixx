module;

#include <QObject>
#include <QString>
#include "../Define/DllExportMacro.hpp"
#include <cstddef>
#include <functional>

export module Render.Queue.Manager;

import Render.JobModel;
import Utils.Id;

export namespace ArtifactCore {

// レンダリング実行用のコールバック関数型
// 引数: コンポジションID, フレーム番号, 出力パス
using RenderFrameFunc = std::function<void(const ArtifactCore::Id&, int, const QString&)>;

class LIBRARY_DLL_API RendererQueueManager:public QObject {
private:
 class Impl;
 Impl* impl_;
 explicit RendererQueueManager(QObject* parent = nullptr);
 //~RendererQueueManager();
 RendererQueueManager(const RendererQueueManager&) = delete;
 RendererQueueManager& operator=(const RendererQueueManager&) = delete;

public:
 //explicit RendererQueueManager(QObject* parent=nullptr);
 ~RendererQueueManager();
 RenderJobModel* model();
 static RendererQueueManager& instance();

 void startRendering();
 void startRenderingAllQueue();
 void addJob(const ArtifactCore::Id& compositionId, const QString& name);
 void addJob(const ArtifactCore::Id& compositionId, const QString& name,
             int startFrame, int endFrame, int frameStep = 1);
 bool setJobMfrSettings(int row, bool enabled, int maxConcurrentFrames,
                        std::size_t memoryLimitMB, int retryBackoffMs = 0);
 void clearRenderQueue();
 bool isRenderNow() const;

 // レンダリング実行関数の登録
 void setRenderFrameFunc(RenderFrameFunc func);

#ifdef _DEBUG
 void testRendering();
#else
 void testRendering() {};
#endif
};


};
 



