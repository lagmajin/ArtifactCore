module;
#include <memory>

//#include "../third_party/Eigen/Core"
//#include "../third_party/Eigen/Dense"

#include <stdint.h>

export module Layer2D;

import ImageF32x4;
import Image.ImageF32x4_RGBA;

import Transform;
 import Layer.Blend;
 import Layer.Matte;

 export namespace ArtifactCore {

  class Layer2DSettingPrivate;

  class Layer2DSetting {
   
  public:

   //QPoint position;
   float opacity = 1.0f;
   BlendMode blendMode = BlendMode::Normal;
   MatteMode matteMode = MatteMode::None;
   MatteStack matteStack;
  };


 class Layer2D {
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
 public:
  Layer2D();
  ~Layer2D();
  
  // Transform2D 
  StaticTransform2D transform2D() const;
  void setTransform2D(const StaticTransform2D& t);
  ImageF32x4_RGBA transformedLayer();
  
  // Opacity 
  float opacity() const;
  void setOpacity(float value);
  
  // Blend/Matte 
  BlendMode blendMode() const;
  void setBlendMode(BlendMode mode);
   MatteMode matteMode() const;
   void setMatteMode(MatteMode mode);
   const MatteStack& matteStack() const;
   void setMatteStack(const MatteStack& stack);

  // Image data
  void setImage(const ImageF32x4_RGBA& image);
  ImageF32x4_RGBA image() const;
 };




 };