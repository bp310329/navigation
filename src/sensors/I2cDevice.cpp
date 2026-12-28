#include "sensors/I2cDevice.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
QString systemError() {
    return QString::fromLocal8Bit(std::strerror(errno));
}
}

I2cDevice::I2cDevice(const QString &bus, int address)
    : m_bus(bus), m_address(address) {}

I2cDevice::~I2cDevice() {
    if (m_fd >= 0)
        ::close(m_fd);
}

bool I2cDevice::open() {
    if (m_fd >= 0)
        return true;
    m_fd = ::open(m_bus.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0 || ::ioctl(m_fd, I2C_SLAVE, m_address) < 0) {
        m_errorString = systemError();
        if (m_fd >= 0)
            ::close(m_fd);
        m_fd = -1;
        return false;
    }
    return true;
}

bool I2cDevice::writeRegister(uint8_t reg, uint8_t value) {
    const uint8_t data[2] = { reg, value };
    if (m_fd < 0 || ::write(m_fd, data, 2) != 2) {
        m_errorString = systemError();
        return false;
    }
    return true;
}

bool I2cDevice::readRegisters(uint8_t reg, uint8_t *data, int count) {
    if (m_fd < 0 || ::write(m_fd, &reg, 1) != 1 || ::read(m_fd, data, count) != count) {
        m_errorString = systemError();
        return false;
    }
    return true;
}

QString I2cDevice::errorString() const {
    return m_errorString;
}
