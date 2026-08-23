#ifndef HTTPSERVER_H
#define HTTPSERVER_H

#pragma once

#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonObject>
#include <QJsonDocument>
#include <QPointer>
#include <QByteArray>
#include <QHash>
#include <QStringList>
#include <QJsonArray>
#include <QCoreApplication>
#include <QDir>
#include <QMutex>
#include <QMutexLocker>
#include <QUrl>
#include <QUrlQuery>

#include <cmath>
#include <climits>
#include <opencv2/opencv.hpp>

#include "FaceDetector.h"
#include "FaceEmbedding.h"
#include "JwtUtil.h"
#include "SqlConnPool.h"
#include "DatabaseManager.h"
#include "ThreadPool.h"
#include "Log.h"

class HttpServer : public QTcpServer {
    Q_OBJECT
public:
    enum PARSE_STATE {
        REQUEST_LINE,
        HEADERS,
        BODY,
        FINISH,
        PARSE_ERROR
    };

    explicit HttpServer(QObject* parent = nullptr);
    ~HttpServer() override;

protected:
    void incomingConnection(qintptr socketDescriptor) override;

signals:
    // Worker thread -> Server(main/socket) thread
    void responseReady(qintptr socketDescriptor, int statusCode, QJsonObject response, bool keepAlive);

private slots:
    void onReadyRead();
    void onDisconnected();
    void onResponseReady(qintptr socketDescriptor, int statusCode, const QJsonObject& response, bool keepAlive);

private:
    struct ParseContext {
		PARSE_STATE state = REQUEST_LINE;
        QString method;
        QString path;
        QString httpVersion;
        QHash<QString, QString> headers;
        QMap<QString, QString> query;  // GET 请求的查询参数
        QByteArray body;
        int contentLength = -1; // 从 Content-Length 解析的值
        int bodyReceived = 0;   // 已接收的 body 字节数
        bool keepAlive = false;
    };

    static constexpr int kMaxBodySize = 10 * 1024 * 1024; // 10MB
    static constexpr int kMaxHeaderSize = 64 * 1024;       // 64KB

    QString reasonPhrase(int statusCode) const;

	// 解析请求行、头部和 body，返回解析后的 ParseContext
    bool parseRequestLine(ParseContext& ctx, QByteArray& buffer);
    bool parseHeaders(ParseContext& ctx, QByteArray& buffer);
    bool parseBody(ParseContext& ctx, QByteArray& buffer);
    bool shouldKeepAlive(const ParseContext& ctx) const;
    // 解析 multipart/form-data，提取 payload 和 image 数据
    bool parseMultipart(const QByteArray& body, const QString& boundary, QString& payloadJson, QByteArray& imageData);
    // Worker only uses descriptor, never socket*
    void processRequest(qintptr socketDescriptor, const ParseContext& ctx);

    // Send in socket thread by descriptor
    void sendResponseByDescriptor(qintptr socketDescriptor, int statusCode, const QJsonObject& json, bool keepAlive);

    // Business handlers: output status/json only (no socket operation)
    void handleDeviceAuth(const ParseContext& ctx, int& statusCode, QJsonObject& res);
    void handleSync(const ParseContext& ctx, int& statusCode, QJsonObject& res);
    void handleUpload(const ParseContext& ctx, int& statusCode, QJsonObject& res);
    void handleRecognizeFace(const ParseContext& ctx, int& statusCode, QJsonObject& res);
    JwtUtil::JwtVerifyResult checkAuth(const ParseContext& ctx, QJsonObject& claims);

    FaceDetector mFaceDetector;
    FaceEmbedding mFaceEmbedding;
    bool mModelsLoaded = false;
    QMutex mAiMutex;

    QHash<QTcpSocket*, ParseContext> mParseContexts;
    QHash<QTcpSocket*, QByteArray> mReadBuffers;
    QHash<qintptr, QPointer<QTcpSocket>> mSocketsByDesc;
};

#endif // HTTPSERVER_H
