#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <optional>

#include "sensors/CompassCalibration.h"
#include "sensors/I2cDevice.h"

// Tilt-compensated compass: a QMC5883P magnetometer (GY-271 board) and an
// ADXL345 accelerometer on the same I2C bus, mounted together roughly level.
//
// The accelerometer gives the direction of gravity, so the magnetic field
// can be projected onto the horizontal plane whatever the tilt. The result
// is the horizontal field in the device's own axes (forward = the
// accelerometer's X axis, right = its Y axis), and from it the magnetic
// heading of that forward axis. Turning that into the true direction of
// travel is left to HeadingProvider, which learns the remaining offsets
// from GPS.
class CompassSensor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

    // Both chips answer
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // A calibration is stored; without one the readings are not usable
    Q_PROPERTY(bool calibrated READ calibrated NOTIFY calibrationChanged)
    // Calibration in progress: the device should be turned in all directions
    Q_PROPERTY(bool calibrating READ calibrating NOTIFY calibratingChanged)
    // 0-1: how many orientations the calibration has seen so far
    Q_PROPERTY(double calibrationProgress READ calibrationProgress NOTIFY calibrationProgressChanged)
    // Why the last calibration failed, empty otherwise
    Q_PROPERTY(QString calibrationError READ calibrationError NOTIFY calibrationErrorChanged)
    // The measured field does not look like the Earth's (wrong strength or
    // angle): something magnetic nearby. No readings are passed on then.
    Q_PROPERTY(bool disturbed READ disturbed NOTIFY disturbedChanged)

public:
    explicit CompassSensor(const QString &bus = QStringLiteral("/dev/i2c-1"),
                           QObject *parent = nullptr);

    bool available() const;
    bool calibrated() const;
    bool calibrating() const;
    double calibrationProgress() const;
    QString calibrationError() const;
    bool disturbed() const;

    void start();

    Q_INVOKABLE void startCalibration();
    Q_INVOKABLE void cancelCalibration();

signals:
    void availableChanged();
    void calibrationChanged();
    void calibratingChanged();
    void calibrationProgressChanged();
    void calibrationErrorChanged();
    void disturbedChanged();
    // A new reading: the horizontal field in the device's axes (gauss),
    // x = forward, y = right. Only while calibrated and not disturbed.
    void fieldMeasured(QPointF horizontalField);

private:
    bool initChips();
    void sample();
    void recordCalibrationSample(const CompassSample &sample);
    void finishCalibration();
    void setAvailable(bool available);
    void setCalibrationError(const QString &error);
    void checkDisturbance(const Vector3 &field, const Vector3 &down);

    I2cDevice m_accelerometer;
    I2cDevice m_magnetometer;
    QTimer m_timer;
    bool m_available = false;
    bool m_errorLogged = false;
    int m_failedReads = 0;
    int m_retryCounter = 0;

    Vector3 m_gravity { 0, 0, 0 };  // low-pass filtered acceleration
    bool m_hasGravity = false;

    std::optional<CompassCalibration> m_calibration;
    bool m_calibrating = false;
    QElapsedTimer m_calibrationTime;
    QList<CompassSample> m_calibrationSamples;
    std::array<int, 14> m_orientationCounts {};
    double m_calibrationProgress = 0.0;
    QString m_calibrationError;

    // Smoothed strength and inclination of the field, compared with the
    // calibration's
    double m_strength = 0.0;
    double m_inclination = 0.0;
    bool m_hasFieldShape = false;
    bool m_disturbed = false;
    int m_disturbanceCounter = 0;   // readings in a row against the current state
};
