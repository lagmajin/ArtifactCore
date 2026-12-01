module;
#include <utility>

#include <QtGui/QMatrix4x4>
#include <QtGui/QTransform>
#include <glm/glm.hpp>
#include "../Define/DllExportMacro.hpp"


export module Transform.Hlper;

import Transform;
import Math.Matrix4x4;

export namespace ArtifactCore
{

LIBRARY_DLL_API glm::f32mat4 calcTransform();

LIBRARY_DLL_API glm::f32mat4 toTransform2D(const StaticTransform2D& transform);

LIBRARY_DLL_API QTransform makeLayerTransform2D(double positionX, double positionY,
                                                double rotationDegrees,
                                                double scaleX, double scaleY,
                                                double anchorX, double anchorY);

LIBRARY_DLL_API QTransform combineLayerTransform2D(const QTransform& local,
                                                   const QTransform& parent);

LIBRARY_DLL_API QMatrix4x4 makeLayerTransform3D(double positionX, double positionY,
                                               double positionZ,
                                               double rotationZDegrees,
                                               double scaleX, double scaleY,
                                               double scaleZ,
                                               double anchorX, double anchorY,
                                               double anchorZ);

LIBRARY_DLL_API QMatrix4x4 combineLayerTransform3D(const QMatrix4x4& local,
                                                   const QMatrix4x4& parent);

LIBRARY_DLL_API Matrix4x4 makeLayerMatrix4x4(double positionX, double positionY,
                                             double positionZ,
                                             double rotationZDegrees,
                                             double scaleX, double scaleY,
                                             double scaleZ,
                                             double anchorX, double anchorY,
                                             double anchorZ);

LIBRARY_DLL_API Matrix4x4 combineLayerMatrix4x4(const Matrix4x4& local,
                                                const Matrix4x4& parent);

/// Orbital elements describing an elliptical orbit around a central body.
/// Angles are in degrees, lengths in layer units, and `periodSeconds` is the
/// time for one full revolution.  The evaluator reproduces Kepler's laws:
/// the areal velocity is constant, so a body sweeps a non-uniform angular
/// speed along the ellipse instead of moving linearly.
struct CelestialOrbitElements {
  /// Semi-major axis (half of the long axis of the ellipse).
  double semiMajorAxis = 100.0;
  /// Eccentricity. 0 is a circle, values below 1 stay closed.
  double eccentricity = 0.0;
  /// Inclination of the orbital plane relative to the reference plane.
  double inclinationDegrees = 0.0;
  /// Longitude of the ascending node (where the orbit crosses the reference
  /// plane). Rotates the orbit around its vertical axis.
  double ascendingNodeDegrees = 0.0;
  /// Argument of periapsis: orientation of the ellipse inside its own plane.
  double argumentOfPeriapsisDegrees = 0.0;
  /// Orbital period in seconds. Non-positive values are treated as static.
  double periodSeconds = 10.0;
  /// Phase offset in degrees at time zero.
  double phaseDegrees = 0.0;
  /// Direction of travel: 1.0 is counter-clockwise, -1.0 clockwise.
  double direction = 1.0;
  /// Spin of the body around its own axis, in degrees per second.
  double spinDegreesPerSecond = 0.0;
};

/// Result of evaluating a CelestialOrbitElements at one point in time.
struct CelestialOrbitState {
  /// Position relative to the central body.
  float positionX = 0.0f;
  float positionY = 0.0f;
  float positionZ = 0.0f;
  /// Accumulated self-rotation in degrees.
  float spinDegrees = 0.0f;
  /// Orbital speed in units per second, used to orient trailing bodies.
  float speed = 0.0f;
  /// Direction of travel in the orbit plane, normalized.
  float velocityX = 1.0f;
  float velocityY = 0.0f;
  float velocityZ = 0.0f;
};

/// Evaluates an elliptical orbit at `timeSeconds` using Kepler's equation.
/// The mean anomaly is converted to the eccentric anomaly with a bounded
/// Newton iteration, so the result is allocation free and deterministic.
LIBRARY_DLL_API CelestialOrbitState evaluateCelestialOrbit(
    const CelestialOrbitElements& elements, double timeSeconds);

/// Builds a rotation matrix that keeps the body's up axis aligned with the
/// orbital plane normal while facing along the direction of travel.
LIBRARY_DLL_API QMatrix4x4 makeCelestialOrbitOrientation(
    const CelestialOrbitState& state, double inclinationDegrees,
    double ascendingNodeDegrees, double argumentOfPeriapsisDegrees);





};
