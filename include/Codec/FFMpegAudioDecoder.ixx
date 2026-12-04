module;
class tst_QList;
#include "../Define/DllExportMacro.hpp"
#include <QList>
#include <QString>
export module Media.Encoder.FFmpegAudioDecoder;

import Utils.Size.Like;
import Utils.String.UniString;
import Audio.Segment;

export namespace ArtifactCore
{

 class LIBRARY_DLL_API FFmpegAudioDecoder
 {
 private:
  class Impl;
  Impl* impl_;
 public:
  FFmpegAudioDecoder();
  ~FFmpegAudioDecoder();
  bool openFile(const QString& path);
  void closeFile();
  void seek(double seek);
  void fillCacheAsync(double start, double end);
  void flush();
  bool isSameFile(const UniString& path) const;
  bool decodeNextSegment(AudioSegment& out);
  int sampleRate() const;
  int channelCount() const;
  bool isEndOfStream() const;
 };




};
