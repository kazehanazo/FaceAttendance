#ifndef SERVERCONFIG_H
#define SERVERCONFIG_H

#include <QObject>
#include <QFile>
#include <QCoreApplication>
#include <QSettings>
#include <QDir>
#include <QStandardPaths>
#include <QFileInfo>

class ServerConfig
{
public:

    static ServerConfig& instance();
    bool load();
    bool save();
    QString serverUrl() const;
    QString wsUrl() const;
    QString deviceId() const;
    QString deviceSecret() const;
    QString lastSyncTime() const;
    void setServerUrl(const QString& serverUrl);
    void setWsUrl(const QString& wsUrl);
    void setDeviceId(const QString& deviceId);
    void setDeviceSecret(const QString& deviceSecret);
    void setLastSyncTime(const QString& timestamp);
private:
    ServerConfig();
    ServerConfig(const ServerConfig&) = delete;
    ServerConfig& operator=(const ServerConfig&) = delete;
    QString configPath() const;
    bool createDefaultConfig();
    void repairConfig();

    QString mServerUrl;
    QString mWsUrl;
    QString mDeviceId;
    QString mDeviceSecret;
    QString mLastSyncTime;
};

#endif // SERVERCONFIG_H
