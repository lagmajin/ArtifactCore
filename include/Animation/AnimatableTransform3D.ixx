module;
#include <cstddef>
#include <cstdint>
#include <vector>
#define DILIGENT_BASICMATH_DISABLE_HASH_SUPPORT
#include <DiligentCore/Common/interface/BasicMath.hpp>
#undef DILIGENT_BASICMATH_DISABLE_HASH_SUPPORT
#include "../Define/DllExportMacro.hpp"

export module Animation.Transform3D;

import Time.Rational;
import Math.Interpolation.Types;
import Property.Abstract;
import Memory.SharedPtr;

export namespace ArtifactCore
{
 using namespace Diligent;

 enum class TransformChannel {
   PositionX, PositionY, PositionZ, Rotation, RotationX, RotationY,
   ScaleX, ScaleY, ScaleZ, AnchorX, AnchorY, AnchorZ
 };

 enum class AutoOrientMode : int {
   Off = 0,
   AlongPath = 1,
   AlongPathAtFrameStart = 2,
 };

  struct Transform3DSnapshot {
    float positionX = 0.0f;
    float positionY = 0.0f;
    float positionZ = 0.0f;
    float rotation = 0.0f;
    float rotationX = 0.0f;
    float rotationY = 0.0f;
    float rotationZ = 0.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float scaleZ = 1.0f;
    float anchorX = 0.0f;
    float anchorY = 0.0f;
    float anchorZ = 0.0f;
    bool isZVisible = false;
    float4x4 matrix = float4x4::Identity();
    float4x4 matrixWithAnchor = float4x4::Identity();
    float2 anchorCanvasPosition = float2{0.0f, 0.0f};
  };

  struct PositionSpatialTangents {
    float2 inTangent = float2{0.0f, 0.0f};
    float2 outTangent = float2{0.0f, 0.0f};
    bool linked = true;
  };

 class LIBRARY_DLL_API AnimatableTransform3D
 {
 private:
  class Impl;
  Impl* impl_;
 public:
  AnimatableTransform3D();
  ~AnimatableTransform3D();

  AnimatableTransform3D(const AnimatableTransform3D& other);
  AnimatableTransform3D& operator=(const AnimatableTransform3D& other);
  AnimatableTransform3D(AnimatableTransform3D&& other) noexcept;
  AnimatableTransform3D& operator=(AnimatableTransform3D&& other) noexcept;

  void setInitialPosition(const RationalTime& time, float px, float py);
  void setInitialScale(const RationalTime& time, float xs, float ys);
  void setInitialRotation(const RationalTime& time, float angle);

  inline void setInitalAngle(const RationalTime& time, float angle) { setInitialRotation(time, angle); }

  void setPosition(const RationalTime& time, float x, float y);
  void setPositionZ(const RationalTime& time, float z);
  void setAnchor(const RationalTime& time, float x, float y, float z = 0.0f);
  void setRotation(const RationalTime& time, float degrees);
  void setRotationX(const RationalTime& time, float degrees);
  void setRotationY(const RationalTime& time, float degrees);
  void setRotationZ(const RationalTime& time, float degrees);
  void setScale(const RationalTime& time, float xs, float ys);
  void setScale(const RationalTime& time, float xs, float ys, float zs);
  void setCurrentPosition(float x, float y);
  void setCurrentPositionZ(float z);
  void setCurrentRotation(float degrees);
  void setCurrentRotationX(float degrees);
  void setCurrentRotationY(float degrees);
  void setCurrentRotationZ(float degrees);
  void setCurrentScale(float xs, float ys);
  void setCurrentAnchor(float x, float y, float z = 0.0f);

  void setAutoOrient(bool enabled);
  bool isAutoOrient() const;
  void setAutoOrientMode(AutoOrientMode mode);
  AutoOrientMode autoOrientMode() const;

  // キー格納・評価の時刻スケール(例: コンポfps)。未設定時は24(従来互換)。
  void setKeyframeTimeScale(int64_t scale);
  int64_t keyframeTimeScale() const;
  // The editor and native transform APIs share this property, including keys.
  SharedPtr<AbstractProperty> channelProperty(TransformChannel channel) const;

  size_t size() const;

  float positionX() const;
  float positionY() const;
  float positionZ() const;
  float rotation() const;
  float rotationX() const;
  float rotationY() const;
  float rotationZ() const;
  float initialRotation() const;
  float scaleX() const;
  float scaleY() const;
  float scaleZ() const;
  float anchorX() const;
  float anchorY() const;
  float anchorZ() const;

  float positionXAt(const RationalTime& time) const;
  float positionYAt(const RationalTime& time) const;
  float positionZAt(const RationalTime& time) const;
  float rotationAt(const RationalTime& time) const;
  float rotationXAt(const RationalTime& time) const;
  float rotationYAt(const RationalTime& time) const;
  float rotationZAt(const RationalTime& time) const;
  float scaleXAt(const RationalTime& time) const;
  float scaleYAt(const RationalTime& time) const;
  float anchorXAt(const RationalTime& time) const;
  float anchorYAt(const RationalTime& time) const;
  float anchorZAt(const RationalTime& time) const;
  float2 anchorPosition() const;
  float2 anchorPositionAt(const RationalTime& time) const;

  float4x4 getMatrix() const;
  float4x4 getAllMatrix() const;
  float4x4 getMatrixAt(const RationalTime& time) const;
  float4x4 getAllMatrixAt(const RationalTime& time) const;
  Transform3DSnapshot snapshot() const;
  Transform3DSnapshot snapshotAt(const RationalTime& time) const;
  
  bool hasPositionKeyFrameAt(const RationalTime& time) const;
  bool hasRotationKeyFrameAt(const RationalTime& time) const;
  bool hasScaleKeyFrameAt(const RationalTime& time) const;
  bool setPositionKeyFrameValueAt(const RationalTime& time, float x, float y);
  bool setPositionKeyFrameInterpolationAt(const RationalTime& time,
                                         InterpolationType xInterpolation,
                                         InterpolationType yInterpolation);
  bool setPositionKeyFrameSpatialTangentsAt(
      const RationalTime& time, const PositionSpatialTangents& tangents);
  bool positionKeyFrameSpatialTangentsAt(
      const RationalTime& time, PositionSpatialTangents& tangents) const;
  bool hasPositionSpatialTangents() const;
  bool removePositionKeyFrameSpatialTangentsAt(const RationalTime& time);
  InterpolationType positionXKeyFrameInterpolationAt(const RationalTime& time) const;
  InterpolationType positionYKeyFrameInterpolationAt(const RationalTime& time) const;
  
  void removePositionKeyFrameAt(const RationalTime& time);
  void removeRotationKeyFrameAt(const RationalTime& time);
  void removeScaleKeyFrameAt(const RationalTime& time);
  
  void clearPositionKeyFrames();
  void clearRotationKeyFrames();
  void clearScaleKeyFrames();
  void clearAllKeyFrames();
  
  size_t getPositionKeyFrameCount() const;
  size_t getRotationKeyFrameCount() const;
  size_t getScaleKeyFrameCount() const;
  
  std::vector<RationalTime> getPositionKeyFrameTimes() const;
  std::vector<RationalTime> getRotationKeyFrameTimes() const;
  std::vector<RationalTime> getScaleKeyFrameTimes() const;
  std::vector<RationalTime> getAllKeyFrameTimes() const;
 };

};
