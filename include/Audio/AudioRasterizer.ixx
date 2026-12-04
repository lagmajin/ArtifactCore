module;
#include <algorithm>
#include <QVector>
export module Audio.Rasterizer;

export namespace ArtifactCore
{
 struct WaveformData {
  QVector<float> minValues;
  QVector<float> maxValues;
  bool isEmpty() const { return minValues.isEmpty() || maxValues.isEmpty(); }
  int binCount() const { return std::min(minValues.size(), maxValues.size()); }
 };

 class AudioRasterizer
 {
 private:


 public:
  static WaveformData rasterize(const QVector<float>& samples, int binCount);
  static WaveformData rasterizeInterleaved(const QVector<float>& samples,
                                            int channels, int binCount);

 };

};
