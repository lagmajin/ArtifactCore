module;
#include <QString>
export module IO.Async.ImageWriterManager;

import Image.Raw;
import Memory.SharedPtr;



export namespace ArtifactCore {

 class AsyncImageWriterManager {
 private:
  class Impl;
  Impl* impl_;
  AsyncImageWriterManager(const AsyncImageWriterManager&) = delete;
  AsyncImageWriterManager& operator=(const AsyncImageWriterManager&) = delete;


 public:
  AsyncImageWriterManager();
  ~AsyncImageWriterManager();
  void enqueueWriter(const QString& filepath,RawImagePtr image);
  bool hasRenderQueue() const;

 };

 using AsyncImageWriteManagerPtr = SharedPtr<AsyncImageWriterManager>;

	AsyncImageWriteManagerPtr makeImageWriterManager()
 {
  return makeShared<AsyncImageWriterManager>();
 }

};



