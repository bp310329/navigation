#include "system/SystemController.h"

#include <QDebug>

SystemController::SystemController(QObject *parent)
    : QObject(parent) {
    connect(&m_process, &QProcess::errorOccurred,
            this, [this](QProcess::ProcessError error) {
        // Any other error is followed by finished()
        if (error == QProcess::FailedToStart)
            fail(m_process.errorString());
    });
    // On success, keep shuttingDown set until the system stops the application
    connect(&m_process, &QProcess::finished,
            this, [this](int exitCode, QProcess::ExitStatus status) {
        if (status != QProcess::NormalExit || exitCode != 0)
            fail(QString::fromLocal8Bit(m_process.readAllStandardError()).trimmed());
    });
}

bool SystemController::shuttingDown() const {
    return m_shuttingDown;
}

QString SystemController::errorString() const {
    return m_errorString;
}

void SystemController::shutdown() {
    if (m_shuttingDown)
        return;
    clearError();

#ifdef Q_OS_LINUX
    setShuttingDown(true);
    // There is no one to type a password, so fail instead of asking for it
    m_process.start(QStringLiteral("systemctl"),
                    { QStringLiteral("--no-ask-password"), QStringLiteral("poweroff") });
#else
    // Do not turn off a development computer
    fail(QStringLiteral("only supported on Linux"));
#endif
}

void SystemController::clearError() {
    setErrorString(QString());
}

void SystemController::fail(const QString &reason) {
    qWarning().noquote() << "Shutdown failed:" << reason;
    setErrorString(tr("Could not shut down the device"));
    setShuttingDown(false);
}

void SystemController::setShuttingDown(bool shuttingDown) {
    if (m_shuttingDown == shuttingDown)
        return;
    m_shuttingDown = shuttingDown;
    emit shuttingDownChanged();
}

void SystemController::setErrorString(const QString &errorString) {
    if (m_errorString == errorString)
        return;
    m_errorString = errorString;
    emit errorStringChanged();
}
