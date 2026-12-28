#include "power/Mcp3208.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
// The MCP3208 is specified up to 1 MHz at 2.7 V supply
constexpr unsigned SpiSpeedHz = 1000000;

QString systemError() {
    return QString::fromLocal8Bit(std::strerror(errno));
}
}

Mcp3208::Mcp3208(const QString &device)
    : m_device(device) {}

Mcp3208::~Mcp3208() {
    if (m_fd >= 0)
        ::close(m_fd);
}

bool Mcp3208::open() {
    if (m_fd >= 0)
        return true;
    m_fd = ::open(m_device.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0) {
        m_errorString = systemError();
        return false;
    }
    quint8 mode = SPI_MODE_0;
    quint8 bits = 8;
    quint32 speed = SpiSpeedHz;
    if (::ioctl(m_fd, SPI_IOC_WR_MODE, &mode) < 0
        || ::ioctl(m_fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0
        || ::ioctl(m_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
        m_errorString = systemError();
        ::close(m_fd);
        m_fd = -1;
        return false;
    }
    m_errorString.clear();
    return true;
}

int Mcp3208::read(int channel) {
    if (m_fd < 0 || channel < 0 || channel > 7)
        return -1;

    // Start bit, single-ended, channel D2..D0; the 12-bit result comes back
    // in the low nibble of the second byte and the whole third byte
    quint8 tx[3] = { quint8(0x06 | (channel >> 2)), quint8((channel & 3) << 6), 0 };
    quint8 rx[3] = {};

    spi_ioc_transfer transfer{};
    transfer.tx_buf = reinterpret_cast<quintptr>(tx);
    transfer.rx_buf = reinterpret_cast<quintptr>(rx);
    transfer.len = sizeof tx;
    transfer.speed_hz = SpiSpeedHz;
    transfer.bits_per_word = 8;

    if (::ioctl(m_fd, SPI_IOC_MESSAGE(1), &transfer) < 0) {
        m_errorString = systemError();
        return -1;
    }
    return ((rx[1] & 0x0F) << 8) | rx[2];
}

QString Mcp3208::errorString() const {
    return m_errorString;
}
