#include "sensors/I2cDevice.h"

#ifdef Q_OS_LINUX
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

I2cDevice::I2cDevice(const QString &bus, int address)
    : m_bus(bus), m_address(address) {}

I2cDevice::~I2cDevice() {
#ifdef Q_OS_LINUX
    if (m_fd >= 0)
        ::close(m_fd);
#endif
}

bool I2cDevice::open() {
    if (m_fd >= 0)
        return true;
#ifdef Q_OS_LINUX
    m_fd = ::open(m_bus.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0 || ::ioctl(m_fd, I2C_SLAVE, m_address) < 0) {
        m_errorString = QString::fromLocal8Bit(std::strerror(errno));
        if (m_fd >= 0)
            ::close(m_fd);
        m_fd = -1;
        return false;
    }
    return true;
#else
    m_errorString = QStringLiteral("I2C is only supported on Linux");
    return false;
#endif
}

bool I2cDevice::isOpen() const {
    return m_fd >= 0;
}

bool I2cDevice::writeRegister(uint8_t reg, uint8_t value) {
#ifdef Q_OS_LINUX
    const uint8_t data[2] = { reg, value };
    if (m_fd < 0 || ::write(m_fd, data, 2) != 2) {
        m_errorString = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    return true;
#else
    Q_UNUSED(reg); Q_UNUSED(value);
    return false;
#endif
}

bool I2cDevice::readRegisters(uint8_t reg, uint8_t *data, int count) {
#ifdef Q_OS_LINUX
    if (m_fd < 0 || ::write(m_fd, &reg, 1) != 1 || ::read(m_fd, data, count) != count) {
        m_errorString = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    return true;
#else
    Q_UNUSED(reg); Q_UNUSED(data); Q_UNUSED(count);
    return false;
#endif
}

QString I2cDevice::errorString() const {
    return m_errorString;
}
