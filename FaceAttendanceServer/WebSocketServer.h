#ifndef WEBSOCKETSERVER_H
#define WEBSOCKETSERVER_H

#pragma once

#include <QObject>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QPointer>
#include <QList>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <cmath>

#include "DatabaseManager.h"
#include "JwtUtil.h"
#include "Log.h"
#include "SqlConnPool.h"

class WebSocketServer : public QObject
{
    Q_OBJECT

public:
    static WebSocketServer& instance();
    bool init(quint16 port);

public slots:
    void onEmployeeDeleted(qint64 employeeId);
    void onEmployeeUpdated(const EmployeeSyncInfo& info);

private slots:
    void onNewConnection();
    void processTextMessage(const QString& message);
    void processBinaryMessage(const QByteArray& message);
    void socketDisconnected();

private:
    WebSocketServer() = default;
    ~WebSocketServer() override;
    Q_DISABLE_COPY(WebSocketServer)

    void broadcastMessage(const QJsonObject& message);
    QJsonObject handleRecognizeEmbedding(const QJsonObject& request) const;
    JwtUtil::JwtVerifyResult checkSocketAuth(QWebSocket* socket, const QJsonObject& request, QJsonObject& claims) const;
    void sendJson(QWebSocket* socket, const QJsonObject& response) const;

    QWebSocketServer* mServer = nullptr;
    QList<QPointer<QWebSocket>> mClients;
};

#endif // WEBSOCKETSERVER_H
