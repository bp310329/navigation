#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include "power/Mcp3208.h"

// Battery pack: 2S2P Li-ion 18650, measured through a 20k/10k divider on
// channel 0 of an MCP3208 (SPI0, CE0 = GPIO 8, VREF 3.3 V).
//
// The voltage is smoothed, because it sags while the CPU or the screen draws
// more current, and is converted to a charge level along the Li-ion discharge
// curve, which is flat in the middle and steep at both ends. Once the pack
// stays at the empty voltage, emptyReached() is emitted so the device can be
// shut down before the cells are over-discharged.
class BatteryMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

    // False while the ADC cannot be read or gives no plausible voltage
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // Smoothed pack voltage
    Q_PROPERTY(double voltage READ voltage NOTIFY voltageChanged)
    // Remaining charge, 0-100
    Q_PROPERTY(int level READ level NOTIFY levelChanged)
    // The pack is empty and the device is being shut down
    Q_PROPERTY(bool empty READ empty NOTIFY emptyChanged)

public:
    explicit BatteryMonitor(const QString &spiDevice = QStringLiteral("/dev/spidev0.0"),
                            QObject *parent = nullptr);

    bool available() const;
    double voltage() const;
    int level() const;
    bool empty() const;

    void start();

    // Charge level 0-100 for a smoothed pack voltage
    static int levelForVoltage(double packVoltage);

signals:
    void availableChanged();
    void voltageChanged();
    void levelChanged();
    void emptyChanged();
    // The pack has stayed at or below the empty voltage; emitted once
    void emptyReached();

private:
    void sample();
    // Pack voltage from the median of a burst of readings, or a negative
    // value when the ADC cannot be read
    double readPackVoltage();
    void setAvailable(bool available);

    Mcp3208 m_adc;
    QTimer m_timer;
    bool m_available = false;
    bool m_errorLogged = false;
    double m_voltage = 0;
    int m_level = 0;
    int m_secondsEmpty = 0;
    bool m_empty = false;
};
