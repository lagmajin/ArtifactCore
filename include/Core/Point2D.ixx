module;
#include <concepts>
#include <cstdint>
#include <QPoint>
#include "../Define/DllExportMacro.hpp"
#include "../ArtifactWidgets/include/Define/DllExportMacro.hpp"
#include <opencv2/core/types.hpp>
#include <QPointF>
#include <QVector2D>

export module Core.Point2D;

export namespace ArtifactCore {

 template<typename T>
 concept Point2DLikeF = requires(T p) {
  { getX(p) } -> std::convertible_to<float>;
  { getY(p) } -> std::convertible_to<float>;
 };


 inline float getX(const cv::Point2f& p) { return p.x; }
 inline float getY(const cv::Point2f& p) { return p.y; }


 inline float getX(const QPointF& p) { return static_cast<float>(p.x()); }
 inline float getY(const QPointF& p) { return static_cast<float>(p.y()); }




 class LIBRARY_DLL_API Point2DF{
 private:
  class Impl;
  Impl* impl_;
 public:
  Point2DF();
  ~Point2DF();
  float getX() const;
  float getY() const;
 
 };

 template<typename T>
 concept Point2DLikeI = requires(T p) {
  { getX(p) } -> std::convertible_to<int32_t>;
  { getY(p) } -> std::convertible_to<int32_t>;
 };

 inline int32_t getX(const cv::Point& p) { return p.x; }
 inline int32_t getY(const cv::Point& p) { return p.y; }

 inline int32_t getX(const QPoint& p) { return p.x(); }
 inline int32_t getY(const QPoint& p) { return p.y(); }


 class LIBRARY_DLL_API Point2DI {
 private:
  class Impl;
  Impl* impl_;
 public:
  Point2DI();
  ~Point2DI();

  int32_t getX() const;
  int32_t getY() const;
 };

}
