#include "WebSocketServer.h"

namespace {
constexpr double kRecognitionThreshold = 0.65; // 匹配成功的余弦相似度阈值
// 错误JSON响应
QJsonObject errorResponse(const QString& type, const QString& message)
{
    QJsonObject res;
    res["type"] = type;
    res["ok"] = false;
    res["error"] = message;
    return res;
}
}

WebSocketServer &WebSocketServer::instance()
{
    static WebSocketServer wsServer;
    return wsServer;
}

WebSocketServer::~WebSocketServer()
{
    if (mServer)
    {
        mServer->close();
        delete mServer;
        mServer = nullptr;
    }
    delete mServer;
    qDeleteAll(mClients);
    mClients.clear();
}

bool WebSocketServer::init(quint16 port)
{
    if (mServer)
    {
        mServer->close();
        delete mServer;
        mServer = nullptr;
    }
    mServer = new QWebSocketServer(QStringLiteral("FaceAttendance WS"), QWebSocketServer::NonSecureMode, nullptr);
    if (!mServer->listen(QHostAddress::Any, port))
    {
        LOG_ERROR("WebSocket服务器启动失败");
        delete mServer;
        mServer = nullptr;
        return false;
    }
    LOG_INFO(QString("WebSocket服务器监听端口：%1").arg(port));
    connect(mServer, &QWebSocketServer::newConnection, this, &WebSocketServer::onNewConnection);
    return true;
}

void WebSocketServer::onEmployeeDeleted(qint64 employeeId)
{
    LOG_INFO(QString("WebSocketServer: 员工删除广播，employeeId=%1").arg(employeeId));
    QJsonObject msg;
    msg["type"] = "employee_deleted";
    msg["employeeId"] = QString::number(employeeId);
    broadcastMessage(msg);
}

void WebSocketServer::onEmployeeUpdated(const EmployeeSyncInfo &info)
{
	LOG_INFO(QString("WebSocketServer: 员工信息更新广播, employeeId=%1").arg(info.employeeId));
    QJsonObject msg;
    msg["type"] = "employee_updated";
    msg["employeeId"] = info.employeeId;
    msg["employeeName"] = info.name;
    msg["department"] = info.department;
    msg["feature"] = QString::fromLatin1(info.featureBlob.toBase64());
    msg["updatedAt"] = info.updatedAt.toString(Qt::ISODate);
    msg["createdAt"] = info.createdAt.toString(Qt::ISODate);
    broadcastMessage(msg);
}

void WebSocketServer::onNewConnection()
{
    QWebSocket *socket = mServer->nextPendingConnection();
    if (!socket) return;
    connect(socket, &QWebSocket::textMessageReceived, this, &WebSocketServer::processTextMessage);
    connect(socket, &QWebSocket::binaryMessageReceived, this, &WebSocketServer::processBinaryMessage);
    connect(socket, &QWebSocket::disconnected, this, &WebSocketServer::socketDisconnected);
    mClients.append(socket);
    LOG_INFO(QString("新的WebSocket连接: %1，到达服务器端").arg(socket->peerAddress().toString()));
}

void WebSocketServer::processTextMessage(const QString& message)
{
    QWebSocket *pClient = qobject_cast<QWebSocket *>(sender());
    if (!pClient) return;

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
    {
        LOG_ERROR(QString("WS接收到无效JSON: %1").arg(message));
        sendJson(pClient, errorResponse("error", "Invalid JSON"));
        return;
    }

    const QJsonObject request = doc.object();
    const QString type = request.value("type").toString();
    LOG_INFO(QString("WS接收到消息类型: %1").arg(type));
    // 处理人脸识别请求
    if (type == "recognize_embedding")
    {
        QJsonObject claims;
        JwtUtil::JwtVerifyResult result = checkSocketAuth(pClient, request, claims);
        if (result == JwtUtil::JwtVerifyResult::ERROR)
        {
            sendJson(pClient, errorResponse("recognize_result", "Unauthorized"));
        }
        else if(result == JwtUtil::JwtVerifyResult::Expired)
        {
            sendJson(pClient, errorResponse("recognize_result", "Token expired"));
		}   
        else
        {
            sendJson(pClient, handleRecognizeEmbedding(request));
        }
        return;
    }
    sendJson(pClient, errorResponse("error", "Unsupported message type"));
    return;
}

void WebSocketServer::processBinaryMessage(const QByteArray& message)
{
    QWebSocket* pClient = qobject_cast<QWebSocket*>(sender());
    if (!pClient) return;

    LOG_INFO(QString("WS接收到二进制信息，size=%1").arg(message.size()));
    sendJson(pClient, errorResponse("error", "Binary message is not supported"));
}

void WebSocketServer::socketDisconnected()
{
    QWebSocket *pClient = qobject_cast<QWebSocket *>(sender());
    if (pClient)
    {
        mClients.removeAll(pClient);
        LOG_INFO(QString("WebSocket客户端：%1，已断开连接").arg(pClient->peerAddress().toString()));
        delete pClient;
    }
}

void WebSocketServer::broadcastMessage(const QJsonObject &message)
{
    if (mClients.isEmpty()) return;
    QByteArray jsonData = QJsonDocument(message).toJson(QJsonDocument::Compact);
    for (QPointer<QWebSocket> client : mClients)
    {
        if (client && client->state() == QAbstractSocket::ConnectedState)
        {
            client->sendTextMessage(QString::fromUtf8(jsonData));
        }
    }
}

JwtUtil::JwtVerifyResult WebSocketServer::checkSocketAuth(QWebSocket* socket, const QJsonObject& request, QJsonObject& claims) const
{
    QString token = request.value("token").toString();
    if (token.isEmpty()) return JwtUtil::JwtVerifyResult::ERROR;
    return JwtUtil::verifyToken(token, claims);
}

void WebSocketServer::sendJson(QWebSocket* socket, const QJsonObject& response) const
{
    if (!socket) return;
    socket->sendTextMessage(QString::fromUtf8(QJsonDocument(response).toJson(QJsonDocument::Compact)));
}

QJsonObject WebSocketServer::handleRecognizeEmbedding(const QJsonObject& request) const
{
    const QString requestId = request.value("requestId").toString();
    QJsonObject res;
    res["type"] = "recognize_result";
    res["ok"] = true;
    // 提取 embedding 数组
    const QJsonArray embArray = request.value("embedding").toArray();
    if (embArray.isEmpty())
    {
		LOG_ERROR("WebSocketServer: 人脸识别请求缺少 embedding 数据");
        return errorResponse("recognize_result", "Invalid request payload, missing 'embedding'");
    }

    QVector<float> embedding;
    embedding.reserve(embArray.size());
    for (const QJsonValue& value : embArray)
    {
        if (!value.isDouble())
        {
			LOG_ERROR("WebSocketServer: embedding 数组包含非数值元素");
            return errorResponse("recognize_result", "Embedding must be a numeric array");
        }
        embedding.append(static_cast<float>(value.toDouble()));
    }
    // 从数据库获取所有面部特征
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    QList<FaceInfo> features;
    if (!dbManager.findAllFaceFeatures(db, features))
    {
        return errorResponse("recognize_result", "Database error");
    }
    // 遍历特征，计算余弦相似度
    double maxSimilarity = 0.0;
    long long bestMatchId = -1;
    for (const auto& feat : features)
    {
        const QByteArray blob = feat.featureBlob;
        if (blob.size() != embedding.size() * static_cast<int>(sizeof(float))) continue;

        const float* dbEmb = reinterpret_cast<const float*>(blob.constData());
        double dotProduct = 0.0;
        double normA = 0.0;
        double normB = 0.0;
        for (int i = 0; i < embedding.size(); ++i)
        {
            dotProduct += embedding[i] * dbEmb[i];
            normA += embedding[i] * embedding[i];
            normB += dbEmb[i] * dbEmb[i];
        }

        if (normA == 0.0 || normB == 0.0) continue;
        const double sim = dotProduct / (std::sqrt(normA) * std::sqrt(normB));
        if (sim > maxSimilarity)
        {
            maxSimilarity = sim;
            bestMatchId = feat.employeeId;
        }
    }
    // 判断是否超过阈值
    if (bestMatchId != -1 && maxSimilarity > kRecognitionThreshold)
    {
        EmployeeInfo emp;
        if (dbManager.findEmployeeByEmployeeId(db, bestMatchId, emp))
        {
			LOG_INFO(QString("WebSocketServer: 识别成功: employeeId=%1, name=%2, similarity=%3")
                                .arg(emp.employeeId).arg(emp.name).arg(maxSimilarity));
            res["matched"] = true;
            res["msg"] = "Success";
            res["employeeId"] = QString::number(emp.employeeId);
            res["name"] = emp.name;
            res["department"] = emp.department;
            return res;
        }
    }
	LOG_INFO(QString("WebSocketServer: 识别失败，未匹配到员工或相似度低于阈值: maxSimilarity=%1").arg(maxSimilarity));
    // 未匹配或低于阈值
    res["matched"] = false;
    res["msg"] = "Unknown Face";
    res["employeeId"] = "Unknown";
    return res;
}
