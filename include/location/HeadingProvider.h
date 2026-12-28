#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QTimer>
#include <array>

#include "data/Position.h"

class CompassSensor;
class LocationProvider;

// The direction the vehicle is facing, in degrees clockwise from true north,
// updated many times a second.
//
// From the GPS course while driving faster than about 15 km/h; below that
// from the compass while it delivers readings (found, calibrated and not
// disturbed), otherwise from the GPS course while moving.
//
// While driving straight at speed, the GPS course also corrects the
// compass: it learns, together, the magnetic declination, how the sensors
// are turned in the vehicle and the vehicle's own magnetic field. The model
// for the horizontal field h measured at true heading ψ is
//
//     h_forward =  a cos ψ + b sin ψ + o_forward
//     h_right   = -a sin ψ + b cos ψ + o_right
//
// with (a, b) = H (cos δ, sin δ): field strength H and the angle δ between
// the compass and true north, and o the vehicle's field. It is linear in
// (a, b, o), so recursive least squares learns it as GPS courses arrive.
class HeadingProvider : public QObject {
    Q_OBJECT

public:
    HeadingProvider(LocationProvider *locationProvider, CompassSensor *compass,
                    QObject *parent = nullptr);
    ~HeadingProvider() override;

    bool available() const;
    double heading() const;

signals:
    void availableChanged();
    void headingChanged();

private:
    using Vector4 = std::array<double, 4>;
    using Matrix4 = std::array<Vector4, 4>;

    void onFieldMeasured(QPointF field);
    void onPositionUpdated(const Position &position);
    void learn(double courseDegrees, QPointF field);
    void resetModel(double fieldStrength);
    void loadModel();
    void saveModel();
    void output(double degrees);
    void setAvailable(bool available);

    Vector4 m_model {};          // a, b, o_forward, o_right
    Matrix4 m_covariance {};
    bool m_hasModel = false;
    int m_learnedCourses = 0;
    bool m_aligned = false;      // enough courses learned to trust the model

    QPointF m_averageField;      // over the last second, matched to GPS fixes
    bool m_hasAverageField = false;
    QElapsedTimer m_lastField;

    double m_lastCourse = 0.0;
    QElapsedTimer m_lastCourseTime;
    QElapsedTimer m_lastFastCourse; // last GPS fix fast enough to show its course

    QTimer m_staleTimer;         // the compass stopped delivering readings
    bool m_available = false;
    double m_heading = 0.0;
    double m_smoothX = 0.0;      // smoothed direction as a unit vector
    double m_smoothY = 0.0;
    bool m_hasSmooth = false;
};
