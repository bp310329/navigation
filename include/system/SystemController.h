#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Controls the device the application runs on
class SystemController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

    // True from the request until the system stops the application, or until it fails
    Q_PROPERTY(bool shuttingDown READ shuttingDown NOTIFY shuttingDownChanged)
    // Why the last shutdown request failed, empty otherwise
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    explicit SystemController(QObject *parent = nullptr);

    bool shuttingDown() const;
    QString errorString() const;

    // Powers the device off cleanly: services are stopped and disks unmounted first
    Q_INVOKABLE void shutdown();
    Q_INVOKABLE void clearError();

signals:
    void shuttingDownChanged();
    void errorStringChanged();

private:
    void setShuttingDown(bool shuttingDown);
    void setErrorString(const QString &errorString);
    void fail(const QString &reason);

    QProcess m_process;
    bool m_shuttingDown = false;
    QString m_errorString;
};
