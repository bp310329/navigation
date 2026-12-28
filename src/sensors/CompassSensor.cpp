#include "sensors/CompassSensor.h"

#include <QDebug>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace {
constexpr int Adxl345Address = 0x53;
constexpr int Qmc5883pAddress = 0x2C;
constexpr uint8_t Adxl345DeviceId = 0xE5;
constexpr uint8_t Qmc5883pChipId = 0x80;

constexpr double AccelerationPerCount = 1.0 / 256.0; // g, full resolution
constexpr double FieldPerCount = 1.0 / 3750.0;       // gauss, ±8 G range

constexpr int SampleIntervalMs = 40;                 // 25 Hz
// Gravity is averaged over ~0.5 s: vibration and short accelerations
// would otherwise tip the horizontal plane
constexpr double GravitySmoothing = 0.08;
// After this many failed reads in a row the sensors count as gone
constexpr int MaxFailedReads = 25;

// The field counts as disturbed when its strength or angle to the horizon
// is off from the calibration's by more than this
constexpr double MaximumStrengthError = 0.2;     // fraction
constexpr double MinimumInclinationError = 15.0; // degrees
constexpr double FieldShapeSmoothing = 0.1;
// Readings in a row before the state changes: 0.5 s to disturbed, 2 s back
constexpr int ReadingsUntilDisturbed = 12;
constexpr int ReadingsUntilUndisturbed = 50;

constexpr int CalibrationTimeoutMs = 90000;
// Readings per orientation needed before it counts as seen
constexpr int SamplesPerOrientation = 15;

int16_t littleEndian(const uint8_t *data) {
    return int16_t(uint16_t(data[0]) | uint16_t(data[1]) << 8);
}

Vector3 cross(const Vector3 &a, const Vector3 &b) {
    return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
}

double dot(const Vector3 &a, const Vector3 &b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Vector3 normalized(const Vector3 &a) {
    const double n = std::sqrt(dot(a, a));
    return n > 0 ? Vector3 { a[0] / n, a[1] / n, a[2] / n } : a;
}

// 14 orientations of gravity in the device: the 6 axis directions and the
// 8 diagonals between them
int orientationOf(const Vector3 &acceleration) {
    const Vector3 g = normalized(acceleration);
    static const double d = 1.0 / std::sqrt(3.0);
    static const std::array<Vector3, 14> directions {{
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
        { d, d, d }, { d, d, -d }, { d, -d, d }, { d, -d, -d },
        { -d, d, d }, { -d, d, -d }, { -d, -d, d }, { -d, -d, -d },
    }};
    int best = 0;
    for (int i = 1; i < int(directions.size()); ++i) {
        if (dot(g, directions[i]) > dot(g, directions[best]))
            best = i;
    }
    return best;
}
}

CompassSensor::CompassSensor(const QString &bus, QObject *parent)
    : QObject(parent),
      m_accelerometer(bus, Adxl345Address),
      m_magnetometer(bus, Qmc5883pAddress) {
    m_timer.setInterval(SampleIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &CompassSensor::sample);

    QSettings settings;
    m_calibration = CompassCalibration::load(settings);
}

bool CompassSensor::available() const { return m_available; }
bool CompassSensor::calibrated() const { return m_calibration.has_value(); }
bool CompassSensor::calibrating() const { return m_calibrating; }
double CompassSensor::calibrationProgress() const { return m_calibrationProgress; }
QString CompassSensor::calibrationError() const { return m_calibrationError; }
bool CompassSensor::disturbed() const { return m_disturbed; }

void CompassSensor::start() {
    setAvailable(initChips());
    m_timer.start();
}

bool CompassSensor::initChips() {
    uint8_t id = 0;
    if (!m_accelerometer.open() || !m_accelerometer.readRegisters(0x00, &id, 1)
        || id != Adxl345DeviceId) {
        if (!m_errorLogged)
            qWarning().noquote() << "Compass: ADXL345 not found" << m_accelerometer.errorString();
        m_errorLogged = true;
        return false;
    }
    if (!m_magnetometer.open() || !m_magnetometer.readRegisters(0x00, &id, 1)
        || id != Qmc5883pChipId) {
        if (!m_errorLogged)
            qWarning().noquote() << "Compass: QMC5883P not found" << m_magnetometer.errorString();
        m_errorLogged = true;
        return false;
    }

    // ADXL345: full resolution ±2 g, 50 Hz output, measuring
    // QMC5883P: axis signs as in the datasheet, set/reset on, ±8 G range,
    // continuous mode at 50 Hz with the highest oversampling
    const bool ok = m_accelerometer.writeRegister(0x31, 0x08)
                 && m_accelerometer.writeRegister(0x2C, 0x09)
                 && m_accelerometer.writeRegister(0x2D, 0x08)
                 && m_magnetometer.writeRegister(0x29, 0x06)
                 && m_magnetometer.writeRegister(0x0B, 0x08)
                 && m_magnetometer.writeRegister(0x0A, 0xC5);
    if (!ok) {
        qWarning().noquote() << "Compass: cannot configure the sensors";
        return false;
    }
    m_errorLogged = false;
    m_failedReads = 0;
    m_hasGravity = false;
    return true;
}

void CompassSensor::sample() {
    // Retry from time to time, e.g. after a loose connection
    if (!m_available) {
        if (++m_retryCounter % 50 == 0)
            setAvailable(initChips());
        return;
    }

    uint8_t accelerationData[6];
    uint8_t fieldData[6];
    if (!m_accelerometer.readRegisters(0x32, accelerationData, 6)
        || !m_magnetometer.readRegisters(0x01, fieldData, 6)) {
        if (++m_failedReads >= MaxFailedReads) {
            qWarning() << "Compass: sensors stopped answering";
            setAvailable(false);
        }
        return;
    }
    m_failedReads = 0;

    CompassSample reading;
    for (int i = 0; i < 3; ++i) {
        reading.acceleration[i] = littleEndian(accelerationData + 2 * i) * AccelerationPerCount;
        reading.field[i] = littleEndian(fieldData + 2 * i) * FieldPerCount;
    }

    if (m_calibrating) {
        recordCalibrationSample(reading);
        return;
    }

    for (int i = 0; i < 3; ++i) {
        m_gravity[i] = m_hasGravity
            ? m_gravity[i] + GravitySmoothing * (reading.acceleration[i] - m_gravity[i])
            : reading.acceleration[i];
    }
    m_hasGravity = true;

    if (!m_calibration)
        return;

    // The device's horizontal axes: forward is the accelerometer's X axis
    // laid flat, right is perpendicular to it and to gravity
    const Vector3 down = normalized({ -m_gravity[0], -m_gravity[1], -m_gravity[2] });
    const Vector3 x { 1, 0, 0 };
    const double along = dot(x, down);
    const Vector3 forward = normalized({ x[0] - along * down[0], x[1] - along * down[1],
                                         x[2] - along * down[2] });
    const Vector3 right = cross(down, forward);

    const Vector3 field = m_calibration->apply(reading.field);
    checkDisturbance(field, down);
    if (!m_disturbed)
        emit fieldMeasured(QPointF(dot(field, forward), dot(field, right)));
}

// A steel desk, a speaker or a magnet next to the sensors bends the field.
// The heading taken from it can then be off by anything, and turning the
// device a little can swing it a lot; better not to use it at all.
void CompassSensor::checkDisturbance(const Vector3 &field, const Vector3 &down) {
    const double strength = std::sqrt(dot(field, field));
    if (strength <= 0.0)
        return;
    const double inclination = std::asin(std::clamp(dot(field, down) / strength, -1.0, 1.0))
                             * 180.0 / 3.14159265358979323846;
    if (m_hasFieldShape) {
        m_strength += FieldShapeSmoothing * (strength - m_strength);
        m_inclination += FieldShapeSmoothing * (inclination - m_inclination);
    } else {
        m_strength = strength;
        m_inclination = inclination;
        m_hasFieldShape = true;
    }

    const double maximumInclinationError =
        std::max(MinimumInclinationError, 3.0 * m_calibration->inclinationSpread);
    const bool looksDisturbed =
        std::abs(m_strength - m_calibration->fieldStrength)
            > MaximumStrengthError * m_calibration->fieldStrength
        || std::abs(m_inclination - m_calibration->inclination) > maximumInclinationError;

    if (looksDisturbed == m_disturbed) {
        m_disturbanceCounter = 0;
        return;
    }
    if (++m_disturbanceCounter < (looksDisturbed ? ReadingsUntilDisturbed : ReadingsUntilUndisturbed))
        return;
    m_disturbanceCounter = 0;
    m_disturbed = looksDisturbed;
    if (m_disturbed) {
        qInfo().noquote() << "Compass: magnetic disturbance, field" << m_strength
                          << "G at" << m_inclination << "deg; not used";
    } else {
        qInfo().noquote() << "Compass: field back to normal";
    }
    emit disturbedChanged();
}

void CompassSensor::startCalibration() {
    if (!m_available)
        return;
    m_calibrationSamples.clear();
    m_orientationCounts.fill(0);
    m_calibrationProgress = 0.0;
    emit calibrationProgressChanged();
    setCalibrationError({});
    m_calibrationTime.start();
    m_calibrating = true;
    emit calibratingChanged();
}

void CompassSensor::cancelCalibration() {
    if (!m_calibrating)
        return;
    m_calibrating = false;
    m_calibrationSamples.clear();
    emit calibratingChanged();
}

void CompassSensor::recordCalibrationSample(const CompassSample &sample) {
    m_calibrationSamples.append(sample);
    ++m_orientationCounts[orientationOf(sample.acceleration)];

    int seen = 0;
    for (int count : m_orientationCounts)
        seen += count >= SamplesPerOrientation;
    const double progress = double(seen) / m_orientationCounts.size();
    if (!qFuzzyCompare(progress, m_calibrationProgress)) {
        m_calibrationProgress = progress;
        emit calibrationProgressChanged();
    }

    // Done once nearly every orientation has been seen
    if (seen >= int(m_orientationCounts.size()) - 1)
        finishCalibration();
    else if (m_calibrationTime.elapsed() > CalibrationTimeoutMs)
        finishCalibration();
}

void CompassSensor::finishCalibration() {
    m_calibrating = false;
    emit calibratingChanged();

    QString error;
    const std::optional<CompassCalibration> calibration =
        CompassCalibration::fit(m_calibrationSamples, &error);
    m_calibrationSamples.clear();
    if (!calibration) {
        qWarning().noquote() << "Compass: calibration failed:" << error;
        setCalibrationError(error);
        return;
    }

    qInfo().noquote() << "Compass: calibrated, field" << calibration->fieldStrength
                      << "G, inclination" << calibration->inclination << "±"
                      << calibration->inclinationSpread << "deg";
    m_calibration = calibration;
    m_hasFieldShape = false;
    m_disturbanceCounter = 0;
    if (m_disturbed) {
        m_disturbed = false;
        emit disturbedChanged();
    }
    QSettings settings;
    m_calibration->save(settings);
    emit calibrationChanged();
}

void CompassSensor::setAvailable(bool available) {
    if (m_available == available)
        return;
    m_available = available;
    emit availableChanged();
}

void CompassSensor::setCalibrationError(const QString &error) {
    if (m_calibrationError == error)
        return;
    m_calibrationError = error;
    emit calibrationErrorChanged();
}
