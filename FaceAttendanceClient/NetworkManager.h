#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QNetworkReply>
#include <QWebSocket>
#include <QUrl>
#include <QUrlQuery>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QHttpMultiPart>
#include <QTimer>
#include <QDebug>
#include <QAbstractSocket>
#include <QVector>
#include <QAtomicInteger>

class NetworkManager : public QObject
{
    Q_OBJECT
public:
    explicit NetworkManager(QObject* parent = nullptr);
    bool isOnline();
    void setOnline(bool isOnline);

public slots:
    void init();
    void setServerUrl(const QUrl& url);
    void setWebSocketUrl(const QUrl& url);
    void setDeviceId(const QString& deviceId);
    void setDeviceSecret(const QString& deviceSecret);
    void authenticateDevice(const QString& deviceId, const QString& deviceSecret);
    void syncEmployees(const QString& lastSyncTime);
    void uploadAttendance(qint64 syncId, const QString& payload, const QString& imagePath);
    void recognizeFaceEmbedding(const QVector<float>& embedding);
    void retryAuthenticate();
    void connectWebSocket();
    void disconnectWebSocket();

signals:
    void authSucceeded(const QString& msg);
    void authFailed(const QString& msg);
    void syncSucceeded(const QJsonObject& result);
    void syncFailed(const QString& msg);
    void uploadSucceeded(qint64 syncId, const QString& msg);
    void uploadFailed(qint64 syncId, const QString& msg);
    void recognizeSucceeded(const QJsonObject& result);
    void recognizeFailed(const QString& msg);
    void webSocketConnected();
    void webSocketDisconnected();
    void receivedMessage(const QString& msg);
    void employeeDeleted(const qint64& employeeId);
    void employeeUpdated(const QJsonObject& result);

private slots:
    void onHttpFinished(QNetworkReply* reply);
    void onWebSocketTextMessageReceived(const QString& message);
    void onWebSocketConnected();
    void onWebSocketClosed();
    void onWebSocketError(QAbstractSocket::SocketError error);
    void onHeartbeatTimeout();
    void onPongTimeout();
    void onPongReceived(quint64 elapsedTime);

private:

    void postRecognitionPayload(const QJsonArray& embArray);

    QNetworkAccessManager* manager = nullptr;
    QWebSocket* socket = nullptr;
    QUrl mServerUrl;
    QUrl mWsUrl;
    QString mDeviceId;
    QString mDeviceSecret;
    QString mJwtToken;
    QAtomicInteger<bool> mIsOnline{ false };
    QAtomicInteger<bool> mIsAuthenticating{ false };
    QAtomicInteger<bool> mAuthRetryDisabled{ true };
    QTimer* mAuthRetryTimer = nullptr;     // 认证重试定时器
    int authRetryCount = 0;
    int maxAuthRetry = 5;
    QTimer* reconnectTimer = nullptr;      // webSocket重连定时器
    QTimer* mHeartbeatTimer = nullptr;     // 心跳定时器
    QTimer* mPongTimeoutTimer = nullptr;   // 等待 Pong 的超时定时器
    qint64 mLastHeartbeatRequest = 0;
};

#endif // NETWORKMANAGER_H
