#pragma once

#include <QString>
#include <cstdint>

// A device on a Linux I2C bus (/dev/i2c-N), addressed by register
class I2cDevice {
public:
    I2cDevice(const QString &bus, int address);
    ~I2cDevice();
    I2cDevice(const I2cDevice &) = delete;
    I2cDevice &operator=(const I2cDevice &) = delete;

    // Opens the bus if it is not open yet; false when that fails
    bool open();
    bool writeRegister(uint8_t reg, uint8_t value);
    // Reads `count` consecutive registers starting at `reg`
    bool readRegisters(uint8_t reg, uint8_t *data, int count);
    QString errorString() const;

private:
    QString m_bus;
    int m_address;
    int m_fd = -1;
    QString m_errorString;
};
