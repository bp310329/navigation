#include "power/BatteryMonitor.h"

#include <QDebug>

#include <algorithm>
#include <array>
#include <iterator>

namespace {
constexpr int AdcChannel = 0;
constexpr double AdcReference = 3.3;          // V on the VREF pin
constexpr double DividerRatio = (20.0 + 10.0) / 10.0; // (R1 + R2) / R2

constexpr int SampleIntervalMs = 1000;
constexpr int ReadingsPerSample = 15;         // median of a burst against noise
// Exponential smoothing of the samples (time constant ~10 s), so short load
// peaks do not move the level or trigger the shutdown
constexpr double SmoothingFactor = 0.1;

constexpr double EmptyVoltage = 6.0;          // 3.0 V per cell
constexpr int EmptyForSeconds = 10;           // smoothed voltage this long at the limit
// Anything lower is not the pack, but a disconnected wire or a missing ADC
constexpr double MinPlausibleVoltage = 3.0;

// Remaining charge against the voltage of one cell under a light load, from
// 4.15 V (8.3 V pack, full) to 3.0 V (6.0 V pack, empty). Most of the
// capacity is in the flat part between ~3.6 V and ~4.0 V.
struct CurvePoint { double cellVoltage; int level; };
constexpr std::array<CurvePoint, 16> DischargeCurve{{
    { 3.00,   0 }, { 3.20,   1 }, { 3.40,   3 }, { 3.50,   6 },
    { 3.60,  12 }, { 3.65,  19 }, { 3.70,  28 }, { 3.75,  38 },
    { 3.80,  48 }, { 3.85,  58 }, { 3.90,  67 }, { 3.95,  75 },
    { 4.00,  82 }, { 4.05,  89 }, { 4.10,  95 }, { 4.15, 100 },
}};
constexpr int CellsInSeries = 2;
}

BatteryMonitor::BatteryMonitor(const QString &spiDevice, QObject *parent)
    : QObject(parent),
      m_adc(spiDevice) {
    m_timer.setInterval(SampleIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &BatteryMonitor::sample);
}

bool BatteryMonitor::available() const {
    return m_available;
}

double BatteryMonitor::voltage() const {
    return m_voltage;
}

int BatteryMonitor::level() const {
    return m_level;
}

bool BatteryMonitor::empty() const {
    return m_empty;
}

void BatteryMonitor::start() {
    sample();
    m_timer.start();
}

int BatteryMonitor::levelForVoltage(double packVoltage) {
    const double cell = packVoltage / CellsInSeries;
    if (cell <= DischargeCurve.front().cellVoltage)
        return DischargeCurve.front().level;
    if (cell >= DischargeCurve.back().cellVoltage)
        return DischargeCurve.back().level;

    const auto upper = std::upper_bound(
        DischargeCurve.begin(), DischargeCurve.end(), cell,
        [](double v, const CurvePoint &p) { return v < p.cellVoltage; });
    const auto lower = std::prev(upper);
    const double t = (cell - lower->cellVoltage)
                     / (upper->cellVoltage - lower->cellVoltage);
    return qRound(lower->level + t * (upper->level - lower->level));
}

double BatteryMonitor::readPackVoltage() {
    if (!m_adc.open())
        return -1;

    std::array<int, ReadingsPerSample> codes{};
    for (int &code : codes) {
        code = m_adc.read(AdcChannel);
        if (code < 0)
            return -1;
    }
    std::nth_element(codes.begin(), codes.begin() + codes.size() / 2, codes.end());
    const int median = codes[codes.size() / 2];
    return double(median) / (Mcp3208::MaxCode + 1) * AdcReference * DividerRatio;
}

void BatteryMonitor::sample() {
    const double measured = readPackVoltage();
    if (measured < MinPlausibleVoltage) {
        if (!m_errorLogged) {
            qWarning().noquote() << "Battery:"
                                 << (measured < 0 ? m_adc.errorString()
                                                  : QStringLiteral("no voltage on the ADC"));
            m_errorLogged = true;
        }
        // Without a reading the empty check starts over
        m_secondsEmpty = 0;
        setAvailable(false);
        return;
    }
    m_errorLogged = false;

    // The first reading after start or after an outage is taken as it is
    const double smoothed = m_available
        ? m_voltage + SmoothingFactor * (measured - m_voltage)
        : measured;
    if (!qFuzzyCompare(smoothed, m_voltage)) {
        m_voltage = smoothed;
        emit voltageChanged();
    }

    const int level = levelForVoltage(m_voltage);
    if (level != m_level) {
        m_level = level;
        emit levelChanged();
    }
    setAvailable(true);

    if (m_empty)
        return;
    m_secondsEmpty = m_voltage <= EmptyVoltage ? m_secondsEmpty + SampleIntervalMs / 1000 : 0;
    if (m_secondsEmpty >= EmptyForSeconds) {
        qWarning().noquote() << "Battery empty at" << QString::number(m_voltage, 'f', 2)
                             << "V, shutting down";
        m_empty = true;
        emit emptyChanged();
        emit emptyReached();
    }
}

void BatteryMonitor::setAvailable(bool available) {
    if (m_available == available)
        return;
    m_available = available;
    emit availableChanged();
}
