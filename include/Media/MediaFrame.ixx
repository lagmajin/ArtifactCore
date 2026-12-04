module;
#include <QString>
#include <memory>
export module Media.MediaFrame;

export namespace ArtifactCore {

 class MediaFramePrivate;

 class MediaFrame {
 private:
  std::unique_ptr<MediaFramePrivate> const pImpl_;
 public:
  MediaFrame();
  ~MediaFrame();
 };










};
