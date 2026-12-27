#pragma once

#include <QList>
#include <QString>
#include <array>
#include <optional>

class QSettings;

using Vector3 = std::array<double, 3>;

// One reading of both sensors: acceleration in g (ADXL345 axes) and the
// magnetic field in gauss (QMC5883P axes)
struct CompassSample {
    Vector3 acceleration;
    Vector3 field;
};

// Corrects the raw magnetometer readings and expresses them in the
// accelerometer's axes, so both sensors can be used together:
//   field = axes * softIron * (raw - offset)
//
// The offset removes the fixed field of nearby electronics (hard iron), the
// soft-iron matrix the distortion of the sphere into an ellipsoid. The axes
// map is found from the data: the magnetometer chip is not necessarily
// aligned with the accelerometer.
struct CompassCalibration {
    Vector3 offset { 0, 0, 0 };
    std::array<double, 9> softIron { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; // row-major
    std::array<int, 3> axis { 0, 1, 2 };   // accel axis i = sign[i] * corrected[axis[i]]
    std::array<int, 3> sign { 1, 1, 1 };
    double fieldStrength = 0.0;            // gauss, after correction
    double inclination = 0.0;              // degrees, positive pointing down
    double inclinationSpread = 0.0;        // degrees; how well the fit holds

    Vector3 apply(const Vector3 &raw) const;

    // Needs readings in as many orientations as possible: the device turned
    // slowly in all directions. Fails, with `error` set, when they do not
    // fit a consistent field.
    static std::optional<CompassCalibration> fit(const QList<CompassSample> &samples,
                                                 QString *error = nullptr);

    void save(QSettings &settings) const;
    static std::optional<CompassCalibration> load(QSettings &settings);
};
