module;
#include <utility>

#include <algorithm>
#include <cmath>

#include <QtGui/QMatrix4x4>
#include <QtGui/QTransform>
#include <glm/glm.hpp>
#include <glm/ext/matrix_transform.hpp>
#include "../../include/Define/DllExportMacro.hpp"


module Transform.Hlper;

import Math.Matrix4x4;

namespace ArtifactCore
{

 LIBRARY_DLL_API glm::f32mat4 calcTransform()
 {
  glm::f32mat4 result(1.0f);


  return result;
 }

 LIBRARY_DLL_API glm::f32mat4 toTransform2D(const StaticTransform2D& t)
 {
  glm::f32mat4 result(1.0f);
  result = glm::translate(result, glm::vec3(-t.anchorPointX(), -t.anchorPointY(), 0.0f));


  return result;
 }

 LIBRARY_DLL_API QTransform makeLayerTransform2D(double positionX, double positionY,
                                                 double rotationDegrees,
                                                 double scaleX, double scaleY,
                                                 double anchorX, double anchorY)
 {
  QTransform result;
  // AE-like transform order: Translate(Pos) * Rotate(Rot) * Scale(Scale) * Translate(-Anchor)
  result.translate(positionX, positionY);
  result.rotate(rotationDegrees);
  result.scale(scaleX, scaleY);
  result.translate(-anchorX, -anchorY);
  return result;
 }

 LIBRARY_DLL_API QTransform combineLayerTransform2D(const QTransform& local,
                                                    const QTransform& parent)
 {
  // Parent transform is applied in the child's space.
  return local * parent;
 }

 LIBRARY_DLL_API QMatrix4x4 makeLayerTransform3D(double positionX, double positionY,
                                                double positionZ,
                                                double rotationZDegrees,
                                                double scaleX, double scaleY,
                                                double scaleZ,
                                                double anchorX, double anchorY,
                                                double anchorZ)
 {
  QMatrix4x4 result;
  result.translate(positionX, positionY, positionZ);
  result.rotate(rotationZDegrees, 0.0f, 0.0f, 1.0f);
  result.scale(scaleX, scaleY, scaleZ);
  result.translate(-anchorX, -anchorY, -anchorZ);
  return result;
 }

 LIBRARY_DLL_API QMatrix4x4 combineLayerTransform3D(const QMatrix4x4& local,
                                                    const QMatrix4x4& parent)
 {
  return parent * local;
 }

 LIBRARY_DLL_API Matrix4x4 makeLayerMatrix4x4(double positionX, double positionY,
                                              double positionZ,
                                              double rotationZDegrees,
                                              double scaleX, double scaleY,
                                              double scaleZ,
                                              double anchorX, double anchorY,
                                              double anchorZ)
 {
  const Matrix4x4 translate =
      Matrix4x4::translation(static_cast<float>(positionX),
                             static_cast<float>(positionY),
                             static_cast<float>(positionZ));
  const Matrix4x4 rotate =
      Matrix4x4::rotationZ(static_cast<float>(rotationZDegrees));
  const Matrix4x4 scale =
      Matrix4x4::scale(static_cast<float>(scaleX), static_cast<float>(scaleY),
                       static_cast<float>(scaleZ));
  const Matrix4x4 anchor =
      Matrix4x4::translation(static_cast<float>(-anchorX),
                             static_cast<float>(-anchorY),
                             static_cast<float>(-anchorZ));
  return Matrix4x4::multiply(translate,
                             Matrix4x4::multiply(rotate,
                                                 Matrix4x4::multiply(scale, anchor)));
 }

 LIBRARY_DLL_API Matrix4x4 combineLayerMatrix4x4(const Matrix4x4& local,
                                                 const Matrix4x4& parent)
 {
  return Matrix4x4::multiply(parent, local);
 }

namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;
constexpr double kPi = 3.141592653589793238462643383279;
constexpr int kMaxKeplerIterations = 8;
constexpr double kKeplerEpsilon = 1e-9;

double clampFinite(double value, double low, double high) {
  if (!std::isfinite(value)) return low;
  return std::clamp(value, low, high);
}

/// Normalizes an angle in degrees into [0, 360).
double normalizeDegrees(double degrees) {
  if (!std::isfinite(degrees)) return 0.0;
  double wrapped = std::fmod(degrees, 360.0);
  if (wrapped < 0.0) wrapped += 360.0;
  return wrapped;
}

} // namespace

LIBRARY_DLL_API CelestialOrbitState evaluateCelestialOrbit(
    const CelestialOrbitElements& elements, double timeSeconds) {
  CelestialOrbitState state;

  const double semiMajor = clampFinite(elements.semiMajorAxis, 0.0, 1e9);
  const double eccentricity =
      clampFinite(elements.eccentricity, 0.0, 0.999999);
  const double period = clampFinite(elements.periodSeconds, 0.0, 1e9);
  const double direction = elements.direction < 0.0 ? -1.0 : 1.0;
  const double time = std::isfinite(timeSeconds) ? timeSeconds : 0.0;

  state.spinDegrees = static_cast<float>(
      normalizeDegrees(elements.spinDegreesPerSecond * time));

  // A non-positive period keeps the body at its phase offset, which lets an
  // artist park a layer on the orbit without animating anything.
  const double phaseDegrees = normalizeDegrees(elements.phaseDegrees);
  const double phaseRadians = phaseDegrees * kPi / 180.0;
  const double meanMotion = period > 0.0 ? kTwoPi / period : 0.0;
  const double meanAnomaly = phaseRadians + direction * meanMotion * time;

  // Kepler's equation: M = E - e sin E.  Solve for the eccentric anomaly E
  // with a bounded Newton iteration, then recover the true anomaly.
  double eccentricAnomaly = meanAnomaly;
  for (int iteration = 0; iteration < kMaxKeplerIterations; ++iteration) {
    const double f = eccentricAnomaly -
                     eccentricity * std::sin(eccentricAnomaly) - meanAnomaly;
    const double derivative =
        1.0 - eccentricity * std::cos(eccentricAnomaly);
    if (std::abs(derivative) < kKeplerEpsilon) break;
    const double delta = f / derivative;
    eccentricAnomaly -= delta;
    if (std::abs(delta) < kKeplerEpsilon) break;
  }

  const double cosE = std::cos(eccentricAnomaly);
  const double sinE = std::sin(eccentricAnomaly);
  const double trueAnomaly = std::atan2(
      std::sqrt(std::max(0.0, 1.0 - eccentricity * eccentricity)) * sinE,
      cosE - eccentricity);

  // Distance to the central body on the ellipse.
  const double radius = semiMajor * (1.0 - eccentricity * cosE);

  // Position inside the orbital plane, measured from the periapsis direction.
  const double planeX = radius * std::cos(trueAnomaly);
  const double planeY = radius * std::sin(trueAnomaly);

  // Rotate the ellipse inside its own plane (argument of periapsis), tilt the
  // plane (inclination), then rotate the whole orbit around the vertical axis
  // (ascending node).  The order matches the usual orbital element chain.
  const double argument = normalizeDegrees(
                              elements.argumentOfPeriapsisDegrees) * kPi / 180.0;
  const double inclination =
      clampFinite(elements.inclinationDegrees, -360.0, 360.0) * kPi / 180.0;
  const double node =
      normalizeDegrees(elements.ascendingNodeDegrees) * kPi / 180.0;

  const double cosArg = std::cos(argument);
  const double sinArg = std::sin(argument);
  const double rotatedX = planeX * cosArg - planeY * sinArg;
  const double rotatedY = planeX * sinArg + planeY * cosArg;

  const double cosInc = std::cos(inclination);
  const double sinInc = std::sin(inclination);
  const double tiltedX = rotatedX;
  const double tiltedY = rotatedY * cosInc;
  const double tiltedZ = rotatedY * sinInc;

  const double cosNode = std::cos(node);
  const double sinNode = std::sin(node);
  state.positionX = static_cast<float>(tiltedX * cosNode - tiltedY * sinNode);
  state.positionY = static_cast<float>(tiltedX * sinNode + tiltedY * cosNode);
  state.positionZ = static_cast<float>(tiltedZ);

  // Tangent of the ellipse gives the direction of travel.  Differentiating
  // the parametric form keeps the direction correct for any eccentricity.
  const double derivativeX = -std::sin(trueAnomaly);
  const double derivativeY =
      std::sqrt(std::max(0.0, 1.0 - eccentricity * eccentricity)) *
      std::cos(trueAnomaly);
  const double tangentX = derivativeX * cosArg - derivativeY * sinArg;
  const double tangentY = derivativeX * sinArg + derivativeY * cosArg;
  const double tiltedTangentY = tangentY * cosInc;
  const double tiltedTangentZ = tangentY * sinInc;
  double velocityX = tangentX * cosNode - tiltedTangentY * sinNode;
  double velocityY = tangentX * sinNode + tiltedTangentY * cosNode;
  double velocityZ = tiltedTangentZ;
  const double tangentLength = std::sqrt(velocityX * velocityX +
                                         velocityY * velocityY +
                                         velocityZ * velocityZ);
  if (tangentLength > kKeplerEpsilon) {
    velocityX /= tangentLength;
    velocityY /= tangentLength;
    velocityZ /= tangentLength;
  } else {
    velocityX = 1.0;
    velocityY = 0.0;
    velocityZ = 0.0;
  }
  state.velocityX = static_cast<float>(velocityX);
  state.velocityY = static_cast<float>(velocityY);
  state.velocityZ = static_cast<float>(velocityZ);

  // Speed follows from the areal law: r^2 * dtheta/dt is constant, so the
  // angular rate scales with 1 / r^2.
  const double referenceRadius = semiMajor * (1.0 - eccentricity);
  if (referenceRadius > kKeplerEpsilon && radius > kKeplerEpsilon) {
    const double referenceSpeed = referenceRadius * meanMotion;
    const double scale =
        referenceRadius * referenceRadius / (radius * radius);
    state.speed = static_cast<float>(referenceSpeed * scale);
  } else {
    state.speed = 0.0f;
  }

  return state;
}

LIBRARY_DLL_API QMatrix4x4 makeCelestialOrbitOrientation(
    const CelestialOrbitState& state, double inclinationDegrees,
    double ascendingNodeDegrees, double argumentOfPeriapsisDegrees) {
  const double inclination =
      clampFinite(inclinationDegrees, -360.0, 360.0) * kPi / 180.0;
  const double node = normalizeDegrees(ascendingNodeDegrees) * kPi / 180.0;
  const double argument =
      normalizeDegrees(argumentOfPeriapsisDegrees) * kPi / 180.0;

  // Basis of the orbit plane: the node line and the direction perpendicular
  // to it inside the plane.
  const double cosNode = std::cos(node);
  const double sinNode = std::sin(node);
  const double cosInc = std::cos(inclination);
  const double sinInc = std::sin(inclination);

  const double nodeX = cosNode;
  const double nodeY = sinNode;
  const double nodeZ = 0.0;

  const double inPlaneX = -sinNode * cosInc;
  const double inPlaneY = cosNode * cosInc;
  const double inPlaneZ = sinInc;

  // Velocity direction, used as the body's forward axis.
  const double forwardLength =
      std::sqrt(state.velocityX * state.velocityX +
                state.velocityY * state.velocityY +
                state.velocityZ * state.velocityZ);
  const double forwardScale =
      forwardLength > kKeplerEpsilon ? 1.0 / forwardLength : 1.0;
  const double fx = state.velocityX * forwardScale;
  const double fy = state.velocityY * forwardScale;
  const double fz = state.velocityZ * forwardScale;

  // Up axis is the orbit plane normal.
  const double normalX = inPlaneY * nodeZ - inPlaneZ * nodeY;
  const double normalY = inPlaneZ * nodeX - inPlaneX * nodeZ;
  const double normalZ = inPlaneX * nodeY - inPlaneY * nodeX;

  QMatrix4x4 result;
  result.setToIdentity();
  // Columns: right = forward x up, up = normal, forward = velocity.
  double rx = fy * normalZ - fz * normalY;
  double ry = fz * normalX - fx * normalZ;
  double rz = fx * normalY - fy * normalX;
  const double rightLength = std::sqrt(rx * rx + ry * ry + rz * rz);
  if (rightLength > kKeplerEpsilon) {
    rx /= rightLength;
    ry /= rightLength;
    rz /= rightLength;
  } else {
    rx = 1.0;
    ry = 0.0;
    rz = 0.0;
  }

  result(0, 0) = static_cast<float>(rx);
  result(0, 1) = static_cast<float>(normalX);
  result(0, 2) = static_cast<float>(fx);
  result(1, 0) = static_cast<float>(ry);
  result(1, 1) = static_cast<float>(normalY);
  result(1,  2) = static_cast<float>(fy);
  result(2, 0) = static_cast<float>(rz);
  result(2, 1) = static_cast<float>(normalZ);
  result(2, 2) = static_cast<float>(fz);
  result(3, 0) = 0.0f;
  result(3, 1) = 0.0f;
  result(3, 2) = 0.0f;
  result(3, 3) = 1.0f;
  return result;
}

};
