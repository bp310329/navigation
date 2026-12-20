#pragma once

#include <QString>

// MCP3208 12-bit ADC on a Linux spidev device. Single-ended readings only.
class Mcp3208 {
public:
    static constexpr int MaxCode = 4095;

    explicit Mcp3208(const QString &device);
    ~Mcp3208();
    Mcp3208(const Mcp3208 &) = delete;
    Mcp3208 &operator=(const Mcp3208 &) = delete;

    // Opens the device if it is not open yet; false when that fails
    bool open();
    bool isOpen() const;

    // Raw code 0-4095 of `channel` (0-7), or -1 when the transfer fails
    int read(int channel);

    QString errorString() const;

private:
    QString m_device;
    int m_fd = -1;
    QString m_errorString;
};
