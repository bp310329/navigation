#include "power/Mcp3208.h"

#ifdef Q_OS_LINUX
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace {
// The MCP3208 is specified up to 1 MHz at 2.7 V supply
constexpr unsigned SpiSpeedHz = 1000000;
}

Mcp3208::Mcp3208(const QString &device)
    : m_device(device) {}

Mcp3208::~Mcp3208() {
#ifdef Q_OS_LINUX
    if (m_fd >= 0)
        ::close(m_fd);
#endif
}

bool Mcp3208::open() {
    if (m_fd >= 0)
        return true;
#ifdef Q_OS_LINUX
    m_fd = ::open(m_device.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0) {
        m_errorString = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    quint8 mode = SPI_MODE_0;
    quint8 bits = 8;
    quint32 speed = SpiSpeedHz;
    if (::ioctl(m_fd, SPI_IOC_WR_MODE, &mode) < 0
        || ::ioctl(m_fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0
        || ::ioctl(m_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
        m_errorString = QString::fromLocal8Bit(std::strerror(errno));
        ::close(m_fd);
        m_fd = -1;
        return false;
    }
    m_errorString.clear();
    return true;
#else
    m_errorString = QStringLiteral("SPI is only supported on Linux");
    return false;
#endif
}

bool Mcp3208::isOpen() const {
    return m_fd >= 0;
}

int Mcp3208::read(int channel) {
#ifdef Q_OS_LINUX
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
        m_errorString = QString::fromLocal8Bit(std::strerror(errno));
        return -1;
    }
    return ((rx[1] & 0x0F) << 8) | rx[2];
#else
    Q_UNUSED(channel);
    return -1;
#endif
}

QString Mcp3208::errorString() const {
    return m_errorString;
}
