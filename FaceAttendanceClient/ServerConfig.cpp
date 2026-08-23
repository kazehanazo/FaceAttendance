#include "ServerConfig.h"


ServerConfig &ServerConfig::instance()
{
    static ServerConfig config;
    return config;
}

ServerConfig::ServerConfig() {}

QString ServerConfig::configPath() const
{
    return QCoreApplication::applicationDirPath() + "/config/config.ini";
}

bool ServerConfig::createDefaultConfig()
{
    // 确保配置目录存在
    QString path = configPath();
    QDir dir = QFileInfo(path).absoluteDir();
    if (!dir.exists())
    {
        if (!dir.mkpath("."))
        {
            qCritical() << "Failed to create config directory:" << dir.absolutePath();
            return false;
        }
    }
    // 写入默认值
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue("Server/Url", "http://127.0.0.1:8080/api");
    settings.setValue("Server/WebSocket", "ws://127.0.0.1:8081/ws/device");
    settings.setValue("Device/Id", "device-001");
    settings.setValue("Device/Secret", "device-secret-001");
    settings.setValue("Sync/LastSyncTime", "1970-01-01T00:00:00Z");
    settings.sync();
    // 检查写入是否成功
    if (settings.status() != QSettings::NoError)
    {
        qCritical() << "Failed to write default config to" << path;
        return false;
    }
    return true;
}

bool ServerConfig::load()
{
    QFile file(configPath());
    if (!file.exists())
    {
        if (!createDefaultConfig())
        {
            qWarning() << "Config not found";
            return false;
        }
    }
    QSettings settings(configPath(), QSettings::IniFormat);
    mServerUrl = settings.value("Server/Url").toString();
    mWsUrl = settings.value("Server/WebSocket").toString();
    mDeviceId = settings.value("Device/Id").toString();
    mDeviceSecret = settings.value("Device/Secret").toString();
    mLastSyncTime = settings.value("Sync/LastSyncTime").toString();
    if(settings.status() != QSettings::NoError)
    {
        qCritical() << "Load config failed";
        return false;
    }
    return true;
}

bool ServerConfig::save()
{
    // 确保目录存在
    QString path = configPath();
    QDir dir = QFileInfo(path).absoluteDir();
    if (!dir.exists())
    {
        if (!dir.mkpath("."))
        {
            qCritical() << "Cannot create config directory for saving:" << dir.absolutePath();
            return false;
        }
    }
    QSettings settings(configPath(), QSettings::IniFormat);
    settings.setValue("Server/Url", mServerUrl);
    settings.setValue("Server/WebSocket", mWsUrl);
    settings.setValue("Device/Id", mDeviceId);
    settings.setValue("Device/Secret", mDeviceSecret);
    settings.setValue("Sync/LastSyncTime", mLastSyncTime);
    settings.sync();
    if(settings.status() != QSettings::NoError)
    {
        qCritical() << "Save config failed.";
        return false;
    }
    return true;
}

QString ServerConfig::serverUrl() const
{
    return mServerUrl;
}

QString ServerConfig::wsUrl() const
{
    return mWsUrl;
}

QString ServerConfig::deviceId() const
{
    return mDeviceId;
}

QString ServerConfig::deviceSecret() const
{
    return mDeviceSecret;
}

QString ServerConfig::lastSyncTime() const
{
    return mLastSyncTime;
}

void ServerConfig::setServerUrl(const QString &serverUrl)
{
    mServerUrl = serverUrl;
}

void ServerConfig::setWsUrl(const QString &wsUrl)
{
    mWsUrl = wsUrl;
}

void ServerConfig::setDeviceId(const QString &deviceId)
{
    mDeviceId = deviceId;
}

void ServerConfig::setDeviceSecret(const QString &deviceSecret)
{
    mDeviceSecret = deviceSecret;
}

void ServerConfig::setLastSyncTime(const QString &timestamp)
{
    mLastSyncTime = timestamp;
}

