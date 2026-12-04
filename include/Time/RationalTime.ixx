module;
#include <cstdint>
#include "../Define/DllExportMacro.hpp"
export module Time.Rational;

export namespace ArtifactCore {

 class LIBRARY_DLL_API RationalTime {
 private:
  class Impl;
  Impl* impl_;
 public:
  RationalTime();
  RationalTime(std::int64_t value,std::int64_t scale);
  RationalTime(const RationalTime& other);
  RationalTime& operator=(const RationalTime& other);
  ~RationalTime();
  std::int64_t value() const;
  std::int64_t scale() const;
  double toSeconds() const;
  // w肵XP[ifpsȂǁjɕϊۂvalueԂ
  std::int64_t rescaledTo(std::int64_t newScale) const;
  std::int64_t toFrameCount(std::int64_t fps) const;

  // --- ZqI[o[[h (Ԃ̌vZɕK{) ---
  RationalTime operator+(const RationalTime& other) const;
  RationalTime operator-(const RationalTime& other) const;
  bool operator<(const RationalTime& other) const;
  bool operator>(const RationalTime& other) const;
  bool operator<=(const RationalTime& other) const;
  bool operator>=(const RationalTime& other) const;
  bool operator==(const RationalTime& other) const;
  bool operator!=(const RationalTime& other) const;
  // ldoubleibPʁjɕϊ
  double toDouble() const;
  // --- [eBeB ---
  // b琶 (œK؂scaleݒA: 100000)
  static RationalTime fromSeconds(double seconds);
  static RationalTime fromFrameCount(std::int64_t frames, std::int64_t fps);
 };


};
