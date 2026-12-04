module;
#include <QtGui/QTransform>
#include "../Define/DllExportMacro.hpp"

export module Transform._2D;

export namespace ArtifactCore {

 class LIBRARY_DLL_API StaticTransform2D {
 private:
  struct Impl;
  Impl* impl_;
  //std::unique_ptr<Impl> impl_2;
 public:
  StaticTransform2D();
  StaticTransform2D(const StaticTransform2D& other);
  StaticTransform2D(StaticTransform2D&& other) noexcept;
  ~StaticTransform2D();

  StaticTransform2D& operator=(const StaticTransform2D& other);
  StaticTransform2D& operator=(StaticTransform2D&& other) noexcept;

  float x() const;
  float y() const;
  float scaleX() const;
  float scaleY() const;
  void setX(float x);

  void setY(float y);
  float anchorPointX() const;
  float anchorPointY() const;

  void setScaleX(float x);
  void setScaleY(float y);

  void setAnchorPointX(float x);
  void setAnchorPointY(float y);

  void setInitialScaleX(float x);
  void setInitialScaleY(float y);
  void setInitialScale(float x, float y);
  void setTransform2D();
  QTransform toQTransform() const;

  float rotation() const;
  //Point2f anchor() const;
 };









};
