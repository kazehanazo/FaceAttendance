#include "NetworkManager.h"


NetworkManager::NetworkManager(QObject* parent): QObject(parent) {}

void NetworkManager::init()
{
    // HTTP
    manager = new QNetworkAccessManager(this);
    connect(manager, &QNetworkAccessManager::finished, this, &NetworkManager::onHttpFinished);
    // WebSocket
    socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect(socket, &QWebSocket::connected, this, &NetworkManager::onWebSocketConnected);
    connect(socket, &QWebSocket::disconnected, this, &NetworkManager::onWebSocketClosed);
    connect(socket, &QWebSocket::textMessageReceived, this, &NetworkManager::onWebSocketTextMessageReceived);
    connect(socket, &QWebSocket::errorOccurred, this, &NetworkManager::onWebSocketError);
    // 重连定时器
    reconnectTimer = new QTimer(this);
    reconnectTimer->setInterval(10000); // 10秒间隔
    reconnectTimer->setSingleShot(false); // 持续触发
    connect(reconnectTimer, &QTimer::timeout, this, &NetworkManager::connectWebSocket);
    // 认证重试定时器
    mAuthRetryTimer = new QTimer(this);
    mAuthRetryTimer->setInterval(10000);
    mAuthRetryTimer->setSingleShot(true);
    connect(mAuthRetryTimer, &QTimer::timeout, this, &NetworkManager::retryAuthenticate);
    // 心跳定时器：每 60 秒发送一次 ping（可根据需要调整）
    mHeartbeatTimer = new QTimer(this);
    mHeartbeatTimer->setInterval(60000);
    mHeartbeatTimer->setSingleShot(false);
    connect(mHeartbeatTimer, &QTimer::timeout, this, &NetworkManager::onHeartbeatTimeout);
    // 等待 Pong 的超时定时器,  5 秒内收不到 Pong 即视为超时
    mPongTimeoutTimer = new QTimer(this);
    mPongTimeoutTimer->setInterval(5000);
    mPongTimeoutTimer->setSingleShot(true); // 启动单次定时
    connect(mPongTimeoutTimer, &QTimer::timeout, this, &NetworkManager::onPongTimeout);
    connect(socket, &QWebSocket::pong, this, &NetworkManager::onPongReceived);
}

void NetworkManager::setServerUrl(const QUrl &url)
{
    mServerUrl = url;
}

void NetworkManager::setWebSocketUrl(const QUrl &url)
{
    mWsUrl = url;
}

void NetworkManager::setDeviceId(const QString &deviceId)
{
    mDeviceId = deviceId;
}

void NetworkManager::setDeviceSecret(const QString &deviceSecret)
{
    mDeviceSecret = deviceSecret;
}

bool NetworkManager::isOnline()
{
    return mIsOnline.loadAcquire();
}

void NetworkManager::setOnline(bool isOnline)
{
    mIsOnline.storeRelease(isOnline);
}
// 验证人脸考勤设备
void NetworkManager::authenticateDevice(const QString& deviceId, const QString& deviceSecret)
{
    if (mServerUrl.isEmpty())
    {
        qWarning() << "Http Server服务器Url未设置";
        return;
    }
	// 构建认证请求的 URL 和 JSON 负载
    QUrl url = mServerUrl;
    url.setPath("/api/device/auth");
    QJsonObject json;
    json["deviceId"] = deviceId;
    json["deviceSecret"] = deviceSecret;

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = manager->post(req, QJsonDocument(json).toJson(QJsonDocument::Compact));
    reply->setProperty("requestKind", "auth");
}

void NetworkManager::syncEmployees(const QString& lastSyncTime)
{
    if (mServerUrl.isEmpty())
    {
        qWarning() << "Http Server服务器Url未设置";
        return;
    }
    if (mJwtToken.isEmpty())
    {
        if (!mIsAuthenticating.loadAcquire())
        {
            mIsAuthenticating.storeRelease(true);
            authenticateDevice(mDeviceId, mDeviceSecret);
        }
        qWarning() << "缺少JwtToken, 请先获取JwtToken";
        return;
    }
    QUrl url = mServerUrl;
    url.setPath("/api/employees/sync");
    if (!lastSyncTime.isEmpty())
    {
        QUrlQuery query;
        query.addQueryItem("lastSyncTime", lastSyncTime);
        url.setQuery(query);
    }
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Authorization", QString("Bearer %1").arg(mJwtToken).toUtf8());
    QNetworkReply* reply = manager->get(req);
    reply->setProperty("requestKind", "sync");
}
// 上传考勤数据和可选图像
void NetworkManager::uploadAttendance(qint64 syncId, const QString &payload, const QString &imagePath)
{
    if (mServerUrl.isEmpty())
    {
        qWarning() << "Http Server服务器Url未设置";
        return;
    }
    if (mJwtToken.isEmpty())
    {
        if (!mIsAuthenticating)
        {
            mIsAuthenticating.storeRelease(true);
            authenticateDevice(mDeviceId, mDeviceSecret);
        }
        qWarning() << "缺少JwtToken, 请先获取JwtToken";
        return;
    }
    QUrl url = mServerUrl;
    url.setPath("/api/attendance/upload");
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", QString("Bearer %1").arg(mJwtToken).toUtf8());
	// 构建 multipart/form-data 请求体
    QHttpMultiPart* multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    // 第一部分：payload（JSON 字符串）
    QHttpPart jsonPart;
    jsonPart.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant("form-data; name=\"payload\""));
    jsonPart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant("application/json"));
    jsonPart.setBody(payload.toUtf8());
    multi->append(jsonPart);
    // 第二部分：图像文件（可选）
    if (!imagePath.isEmpty())
    {
        QFile* file = new QFile(imagePath);
        if (file->open(QIODevice::ReadOnly))
        {
            QHttpPart imagePart;
            imagePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                                 QVariant("form-data; name=\"image\"; filename=\"image.jpg\""));
            imagePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant("image/jpeg"));
            imagePart.setBodyDevice(file);
			// 让 multi 拥有 file 的生命周期，避免提前删除
            file->setParent(multi);
            multi->append(imagePart);
        }
        else
        {
			// 如果文件无法打开则忽略
            delete file;
        }
    }
    QNetworkReply* reply = manager->post(req, multi);
	// 让 multi 拥有 reply 的生命周期，避免提前删除
    multi->setParent(reply);
    reply->setProperty("requestKind", "upload");
    reply->setProperty("syncId", syncId);
}
// 发送人脸识别请求
void NetworkManager::recognizeFaceEmbedding(const QVector<float>& embedding)
{   
	// 检查 embedding 是否为空，如果为空则直接返回错误结果
    if (embedding.isEmpty())
    {
        emit recognizeFailed("人脸特征为空");
        return;
    }
	// 构建识别请求的 JSON 负载
    QJsonArray embArray;
    for (float value : embedding) embArray.append(value);
    
    // 检查 JWT Token
    if (mJwtToken.isEmpty())
    {
        if (!mIsAuthenticating.loadAcquire())
        {
            mIsAuthenticating.storeRelease(true);
            authenticateDevice(mDeviceId, mDeviceSecret);
        }

        emit recognizeFailed("缺少JwtToken, 请先获取JwtToken");
        return;
    }
    
    QJsonObject obj;
    obj["type"] = "recognize_embedding";
    obj["token"] = mJwtToken;
    obj["embedding"] = embArray;
	// 如果 WebSocket 已连接，则通过 WebSocket 发送识别请求
    if (socket && socket->state() == QAbstractSocket::ConnectedState)
    {
        socket->sendTextMessage(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
        return;
    }
	// 如果 WebSocket 未连接，则通过 HTTP POST 发送识别请求
    postRecognitionPayload(embArray);
}

void NetworkManager::retryAuthenticate()
{
    if (!mIsAuthenticating.loadAcquire() && !mAuthRetryDisabled.loadAcquire())
    {
        mIsAuthenticating.storeRelease(true);
        authenticateDevice(mDeviceId, mDeviceSecret);
    }
}

// 通过 HTTP POST 发送人脸识别请求
void NetworkManager::postRecognitionPayload(const QJsonArray& embArray)
{
    if (mServerUrl.isEmpty())
    {
        emit recognizeFailed("Http Server服务器Url未设置");
        return;
    }
    QJsonObject obj;
    obj["type"] = "recognize_embedding";
    obj["embedding"] = embArray;
    QUrl url = mServerUrl;
    url.setPath("/api/ai/recognize");
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setRawHeader("Authorization", QString("Bearer %1").arg(mJwtToken).toUtf8());
    QNetworkReply* reply = manager->post(req, QJsonDocument(obj).toJson(QJsonDocument::Compact));
    reply->setProperty("requestKind", "recognize");
}

void NetworkManager::connectWebSocket()
{
    if (mWsUrl.isEmpty()) return;
    if (socket->state() == QAbstractSocket::ConnectedState || socket->state() == QAbstractSocket::ConnectingState) return;
    socket->open(mWsUrl);
}

void NetworkManager::disconnectWebSocket()
{
    reconnectTimer->stop();
    if (socket->isValid()) socket->close();
}
// 处理 HTTP 请求完成的回调
void NetworkManager::onHttpFinished(QNetworkReply* reply)
{
    const QVariant statusCodeV = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const int status = statusCodeV.isValid() ? statusCodeV.toInt() : 0;
    const QByteArray data = reply->readAll();
    const QString requestKind = reply->property("requestKind").toString();
    qDebug() << reply->error();
    // ---- 处理网络层错误 ----
    if (reply->error() != QNetworkReply::NoError)
    {
        qDebug() << "http服务器未开启，发送请求发生网络错误";
        // 所有请求发生网络错误都意味着服务不可用
        setOnline(false);
        // 如果是认证请求，且允许自动重试，可启动重试定时器
        if (requestKind == "auth")
        {
            mIsAuthenticating.storeRelease(false);
            if(authRetryCount >= maxAuthRetry)
            {
                // 超出最大重试次数，10分钟重试一次
                mAuthRetryTimer->start(600000);
            }
            else
            {
                int delay = qMin(60, 1 << (authRetryCount + 1)) * 1000; // 指数退避，最多60秒
                mAuthRetryTimer->start(delay);
                authRetryCount++;
            }
            emit authFailed(QString("网络层错误：%1").arg(reply->errorString()));
        }
        else if (requestKind == "sync")
        {
            emit syncFailed(QString("网络层错误：%1").arg(reply->errorString()));
        }
        else if (requestKind == "upload")
        {
            emit uploadFailed(reply->property("syncId").toLongLong(), QString("网络层错误：%1").arg(reply->errorString()));
        }
        else if (requestKind == "recognize")
        {
            emit recognizeFailed(QString("网络层错误：%1").arg(reply->errorString()));
        }
        reply->deleteLater();
        return;
    }
    // 验证设备的响应
    if (requestKind == "auth")
    {
        QJsonObject obj;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject())
        {
            obj = doc.object();
            if(status == 200)
            {
                mJwtToken = obj.value("token").toString();
                setOnline(true);
                authRetryCount = 0;
                mIsAuthenticating.storeRelease(false);
                emit authSucceeded(obj.value("msg").toString());
            }
            else if(status == 400 || status == 401)
            {
                mJwtToken.clear();
                setOnline(false);
                mIsAuthenticating.storeRelease(false);
                mAuthRetryDisabled.storeRelease(true);
                emit authFailed(obj.value("error").toString());
            }
        }
        else
        {
            // 清除无效的 Token
            mJwtToken.clear();
            setOnline(false);
            mIsAuthenticating.storeRelease(false);
            mAuthRetryDisabled.storeRelease(true);
            emit authFailed(QString("JSON Parse Error: %1\nRaw Response: %2").arg(err.errorString(), QString::fromUtf8(data)));
        }
    }
    else if (requestKind == "sync")
    {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject())
        {
            QJsonObject obj = doc.object();
            if(status == 401)
            {
                // 清除无效的 Token
                mJwtToken.clear();
                // 触发重新认证（如果未在进行中）
                if (!mIsAuthenticating.loadAcquire() && mAuthRetryDisabled.loadAcquire())
                {
                    mIsAuthenticating.storeRelease(true);
                    authenticateDevice(mDeviceId, mDeviceSecret);
                }
                qWarning() << "JwtToken错误或已过期, 请先获取最新的JwtToken";
                emit syncFailed(obj.value("error").toString());
            }
            else if (status == 200)
            {
                emit syncSucceeded(obj);
            }
            else
            {
                emit syncFailed(obj.value("error").toString());
            }
        }
        else
        {
            emit syncFailed(QString("JSON Parse Error: %1\nRaw Response: %2").arg(err.errorString(), QString::fromUtf8(data)));
        }

    }
    // 上传考勤数据的响应
    else if (requestKind == "upload")
    {
        QJsonObject obj;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject())
        {
            obj = doc.object();
            if(status == 401)
            {
                // 清除无效的 Token
                mJwtToken.clear();
                // 触发重新认证（如果未在进行中）
                if (!mIsAuthenticating.loadAcquire() && mAuthRetryDisabled.loadAcquire())
                {
                    mIsAuthenticating.storeRelease(true);
                    authenticateDevice(mDeviceId, mDeviceSecret);
                }
                qWarning() << "JwtToken错误或已过期, 请先获取最新的JwtToken";
                emit uploadFailed(reply->property("syncId").toLongLong(), obj.value("error").toString());
            }
            else if (status == 200 || status == 201)
            {
                emit uploadSucceeded(reply->property("syncId").toLongLong(), obj.value("msg").toString());
            }
            else
            {
                emit uploadFailed(reply->property("syncId").toLongLong(), obj.value("error").toString());
            }
        }
        else
        {
            emit uploadFailed(reply->property("syncId").toLongLong(), QString("JSON Parse Error: %1\nRaw Response: %2").arg(err.errorString(), QString::fromUtf8(data)));
        }
    }
	// 人脸识别请求的响应
    else if (requestKind == "recognize")
    {
        QJsonObject obj;
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error == QJsonParseError::NoError && doc.isObject())
        {
            obj = doc.object();
            if(status == 401)
            {
                // 清除无效的 Token
                mJwtToken.clear();
                // 触发重新认证（如果未在进行中）
                if (!mIsAuthenticating.loadAcquire() && mAuthRetryDisabled.loadAcquire())
                {
                    mIsAuthenticating.storeRelease(true);
                    authenticateDevice(mDeviceId, mDeviceSecret);
                }
                qWarning() << "JwtToken错误或已过期, 请先获取最新的JwtToken";
                emit recognizeFailed(obj.value("error").toString());
            }
            else if(status == 200)
            {
                emit recognizeSucceeded(obj);
            }
            else
            {
                emit recognizeFailed(obj.value("error").toString());
            }
        }
        else
        {
            emit recognizeFailed(QString("JSON Parse Error: %1\nRaw Response: %2").arg(err.errorString(), QString::fromUtf8(data)));
        }
    }
    reply->deleteLater();
}
// 处理 WebSocket 接收到的文本消息
void NetworkManager::onWebSocketTextMessageReceived(const QString &message)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8(), &err);
    if (err.error == QJsonParseError::NoError && doc.isObject())
    {
        const QJsonObject obj = doc.object();
        if (obj.value("type").toString() == "recognize_result")
        {
            emit recognizeSucceeded(obj);
        }
        if (obj.value("type").toString() == "employee_updated")
        {
            emit employeeUpdated(obj);
        }
        if (obj.value("type").toString() == "employee_deleted")
        {
            emit employeeDeleted(obj.value("employeeId").toVariant().toLongLong());
        }
    }
    else
    {
        qWarning() << "获取 WebSocket 消息失败:" << err.errorString();
    }
    emit receivedMessage(message);
}
// 处理 WebSocket 连接成功的回调
void NetworkManager::onWebSocketConnected()
{
	qDebug() << "WebSocket连接成功：" << mWsUrl.toString();
    emit webSocketConnected();
    // 设置在线状态并启动心跳
    mHeartbeatTimer->start();
	// 连接成功后停止重连定时器
    reconnectTimer->stop();
}

void NetworkManager::onWebSocketClosed()
{
    emit webSocketDisconnected();
    // 关闭心跳
    mHeartbeatTimer->stop();
    mPongTimeoutTimer->stop();   // 清理挂起的超时定时器
	qDebug() << "WebSocket断开连接，state：" << socket->state();
	// 如果 WebSocket 连接关闭且 wsUrl 不为空，则启动重连定时器
    if (!mWsUrl.isEmpty()) reconnectTimer->start();
}

void NetworkManager::onWebSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error);
	qDebug() << "WebSocket错误:" << socket->errorString();
    if (!mWsUrl.isEmpty() && !reconnectTimer->isActive()) reconnectTimer->start();
}

void NetworkManager::onHeartbeatTimeout()
{
    if (socket && socket->state() == QAbstractSocket::ConnectedState)
    {
        // 发送 ping（WebSocket 协议支持）
        mLastHeartbeatRequest = QDateTime::currentMSecsSinceEpoch();
        socket->ping(QByteArray("keepalive"));
        // 启动超时检测定时器
        mPongTimeoutTimer->start();
    }
}

void NetworkManager::onPongTimeout()
{
    qWarning() << "websocket心跳超时";
    if (socket)
    {
        socket->abort();
    }
}

void NetworkManager::onPongReceived(quint64 elapsedTime)
{
    Q_UNUSED(elapsedTime);
    // 停止超时检测定时器
    mPongTimeoutTimer->stop();
    // 可记录延迟，用于质量监控
    qDebug() << "本次pong信号延迟：" + elapsedTime;
}
