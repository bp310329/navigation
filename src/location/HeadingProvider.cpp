#include "location/HeadingProvider.h"

#include <QDebug>
#include <QSettings>
#include <QVariantList>
#include <cmath>

#include "location/LocationProvider.h"
#include "sensors/CompassSensor.h"

namespace {
constexpr double Pi = 3.14159265358979323846;
constexpr double DegreesToRadians = Pi / 180.0;
constexpr double RadiansToDegrees = 180.0 / Pi;

// Magnetic declination in Poland, 2026: about 6.5° east. Only the starting
// point; the actual offset is learned while driving.
constexpr double InitialDeclination = 6.5;

// GPS courses used for learning: fast enough to be accurate, and driving
// straight, so the course is not lagging behind a turn
constexpr double MinimumLearningSpeed = 5.0;   // m/s, 18 km/h
constexpr double MaximumTurnRate = 4.0;        // degrees per second
// Without a compass, the GPS course is only meaningful while moving
constexpr double MinimumCourseSpeed = 1.5;     // m/s
// Above this the GPS course is used even with a compass: it is not bent by
// the vehicle's steel or currents, and accurate at speed. The compass covers
// slow driving and stops, where the GPS course wanders.
constexpr double GpsCourseSpeed = 4.0;         // m/s, about 15 km/h
constexpr int GpsCourseValidMs = 2500;         // a missed fix or two

// Recursive least squares: old courses fade out over ~10 minutes of driving
constexpr double Forgetting = 0.998;
constexpr double MeasurementVariance = 0.0004; // gauss², noise of one averaged reading
constexpr int CoursesUntilAligned = 30;

// Field averaged over ~1 s for learning; output smoothed over ~0.2 s
constexpr double FieldAveraging = 0.04;
constexpr double OutputSmoothing = 0.2;
constexpr int CompassStaleMs = 1000;
// Changes below this are not passed on, so the map is not redrawn for noise
constexpr double MinimumChange = 0.2;

double normalizeDegrees(double degrees) {
    degrees = std::fmod(degrees, 360.0);
    return degrees < 0 ? degrees + 360.0 : degrees;
}

double angleDifference(double a, double b) {
    double d = std::fmod(a - b + 540.0, 360.0) - 180.0;
    return d;
}
}

HeadingProvider::HeadingProvider(LocationProvider *locationProvider, CompassSensor *compass,
                                 QObject *parent)
    : QObject(parent),
      m_locationProvider(locationProvider),
      m_compass(compass) {
    connect(m_locationProvider, &LocationProvider::positionUpdated,
            this, &HeadingProvider::onPositionUpdated);

    m_staleTimer.setSingleShot(true);
    m_staleTimer.setInterval(CompassStaleMs);
    connect(&m_staleTimer, &QTimer::timeout, this, [this] {
        m_hasAverageField = false;
        m_hasSmooth = false;
        setAvailable(false);
    });

    if (m_compass) {
        connect(m_compass, &CompassSensor::fieldMeasured,
                this, &HeadingProvider::onFieldMeasured);
        // A new calibration changes the field the model was learned for
        connect(m_compass, &CompassSensor::calibrationChanged, this, [this] {
            m_hasModel = false;
            m_learnedCourses = 0;
            if (m_aligned) {
                m_aligned = false;
                emit alignedChanged();
            }
        });
        loadModel();
    }
}

HeadingProvider::~HeadingProvider() {
    if (m_hasModel && m_learnedCourses > 0)
        saveModel();
}

bool HeadingProvider::available() const { return m_available; }
double HeadingProvider::heading() const { return m_heading; }
bool HeadingProvider::aligned() const { return m_aligned; }

void HeadingProvider::onFieldMeasured(QPointF field) {
    m_lastField.start();
    m_staleTimer.start();

    if (!m_hasModel)
        resetModel(std::hypot(field.x(), field.y()));

    m_averageField = m_hasAverageField ? m_averageField + FieldAveraging * (field - m_averageField)
                                       : field;
    m_hasAverageField = true;

    // Driving at speed: the GPS course is shown instead
    if (m_lastFastCourse.isValid() && m_lastFastCourse.elapsed() < GpsCourseValidMs)
        return;

    // Invert the model: remove the vehicle's field, then turn by δ
    const double a = m_model[0], b = m_model[1];
    const double forward = field.x() - m_model[2];
    const double right = field.y() - m_model[3];
    const double magnetic = std::atan2(-right, forward);
    const double offset = std::atan2(b, a);
    output(normalizeDegrees((magnetic + offset) * RadiansToDegrees));
}

void HeadingProvider::onPositionUpdated(const Position &position) {
    if (!position.valid || !position.hasHeading)
        return;

    // No compass, or not delivering: follow the GPS course while moving
    const bool compassActive = m_compass && m_lastField.isValid()
                            && m_lastField.elapsed() < CompassStaleMs;
    if (!compassActive) {
        if (position.speed >= MinimumCourseSpeed) {
            m_hasSmooth = false;  // no smoothing over a GPS fix interval
            output(position.heading);
        }
        return;
    }

    // Learn from the course while driving straight at speed
    const double turnRate = m_lastCourseTime.isValid()
        ? std::abs(angleDifference(position.heading, m_lastCourse))
              / qMax(0.2, m_lastCourseTime.elapsed() / 1000.0)
        : 1e9;
    m_lastCourse = position.heading;
    m_lastCourseTime.start();
    if (position.speed >= MinimumLearningSpeed && turnRate <= MaximumTurnRate
        && m_hasAverageField)
        learn(position.heading, m_averageField);

    if (position.speed >= GpsCourseSpeed) {
        m_lastFastCourse.start();
        m_hasSmooth = false;
        output(position.heading);
    } else {
        m_lastFastCourse.invalidate();
    }
}

void HeadingProvider::learn(double courseDegrees, QPointF field) {
    const double psi = courseDegrees * DegreesToRadians;
    const double c = std::cos(psi), s = std::sin(psi);
    // Two observations per course: the forward and the right component
    const std::array<Vector4, 2> regressors {{ { c, s, 1, 0 }, { -s, c, 0, 1 } }};
    const std::array<double, 2> measured { field.x(), field.y() };

    for (int k = 0; k < 2; ++k) {
        const Vector4 &h = regressors[k];
        Vector4 ph {};
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j)
                ph[i] += m_covariance[i][j] * h[j];
        }
        double denominator = Forgetting * MeasurementVariance;
        for (int i = 0; i < 4; ++i)
            denominator += h[i] * ph[i];
        double predicted = 0.0;
        for (int i = 0; i < 4; ++i)
            predicted += h[i] * m_model[i];
        const double residual = measured[k] - predicted;
        for (int i = 0; i < 4; ++i)
            m_model[i] += ph[i] / denominator * residual;
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j)
                m_covariance[i][j] = (m_covariance[i][j] - ph[i] * ph[j] / denominator) / Forgetting;
        }
    }

    ++m_learnedCourses;
    if (!m_aligned && m_learnedCourses >= CoursesUntilAligned) {
        m_aligned = true;
        emit alignedChanged();
        qInfo().noquote() << "Heading: compass aligned to GPS, offset"
                          << std::atan2(m_model[1], m_model[0]) * RadiansToDegrees << "deg";
    }
    if (m_learnedCourses % 60 == 0)
        saveModel();
}

// Starting point before anything is learned: the compass's forward axis
// pointing forward, declination as in Poland, no field of the vehicle.
// Uncertain enough that the first courses on the road correct it quickly.
void HeadingProvider::resetModel(double fieldStrength) {
    const double delta = InitialDeclination * DegreesToRadians;
    m_model = { fieldStrength * std::cos(delta), fieldStrength * std::sin(delta), 0.0, 0.0 };
    m_covariance = {};
    for (int i = 0; i < 4; ++i)
        m_covariance[i][i] = i < 2 ? 0.04 : 0.01;
    m_hasModel = true;
    m_learnedCourses = 0;
}

void HeadingProvider::loadModel() {
    QSettings settings;
    const QVariantList model = settings.value(QStringLiteral("heading/model")).toList();
    if (model.size() != 4)
        return;
    for (int i = 0; i < 4; ++i)
        m_model[i] = model[i].toDouble();
    // Learned before: trust it, but keep learning
    m_covariance = {};
    for (int i = 0; i < 4; ++i)
        m_covariance[i][i] = 0.001;
    m_hasModel = true;
    m_aligned = settings.value(QStringLiteral("heading/aligned")).toBool();
}

void HeadingProvider::saveModel() {
    QSettings settings;
    settings.setValue(QStringLiteral("heading/model"),
                      QVariantList { m_model[0], m_model[1], m_model[2], m_model[3] });
    settings.setValue(QStringLiteral("heading/aligned"), m_aligned);
}

void HeadingProvider::output(double degrees) {
    // Smoothed as a unit vector, so 359° and 1° average to 0°, not 180°
    const double x = std::cos(degrees * DegreesToRadians);
    const double y = std::sin(degrees * DegreesToRadians);
    if (m_hasSmooth) {
        m_smoothX += OutputSmoothing * (x - m_smoothX);
        m_smoothY += OutputSmoothing * (y - m_smoothY);
    } else {
        m_smoothX = x;
        m_smoothY = y;
        m_hasSmooth = true;
    }
    const double smoothed = normalizeDegrees(std::atan2(m_smoothY, m_smoothX) * RadiansToDegrees);

    const bool wasAvailable = m_available;
    setAvailable(true);
    if (!wasAvailable || std::abs(angleDifference(smoothed, m_heading)) >= MinimumChange) {
        m_heading = smoothed;
        emit headingChanged();
    }
}

void HeadingProvider::setAvailable(bool available) {
    if (m_available == available)
        return;
    m_available = available;
    emit availableChanged();
}
