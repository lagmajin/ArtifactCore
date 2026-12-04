module;
#include <QString>
#include "../Define/DllExportMacro.hpp"
//#include <opencv2/core/cvdef.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <type_traits>
export module Time.Code;

import Time.Rational;

export namespace ArtifactCore {

 class LIBRARY_DLL_API TimeCode final {
 private:
  class Impl;
  Impl* impl_;

 public:
  TimeCode();
  TimeCode(int frame, double fps);
  TimeCode(int h, int m, int s, int f, double fps);
  ~TimeCode();
  TimeCode(const TimeCode& other);
  TimeCode& operator=(const TimeCode& other);

  TimeCode(TimeCode&&) noexcept;
  TimeCode& operator=(TimeCode&&) noexcept;

  void setByFrame(int frame);
  void setByHMSF(int h, int m, int s, int f);
  void setDropFrame(bool enabled);
  bool isDropFrame() const;

  // ---- getters ----
  int frame() const;
  double  fps() const;

  void toHMSF(int& h, int& m, int& s, int& f) const;
  double toSeconds() const;

  std::string toStdString() const;
  QString toString() const;

  void setFromQString(const QString& str);

  // ---- RationalTime連携 ----
  // TimeCodeをRationalTimeに変換（フレーム精度を保持）
  RationalTime toRationalTime() const;
  // RationalTimeからTimeCodeを生成
  static TimeCode fromRationalTime(const RationalTime& rt, double fps);
  // RationalTimeで時間を設定
  void setFromRationalTime(const RationalTime& rt);
 };



};
