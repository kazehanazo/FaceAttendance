#include "HttpServer.h"

HttpServer::HttpServer(QObject* parent) : QTcpServer(parent)
{
    const bool faceModelLoadedOK = mFaceDetector.load();
    const bool embeddingModelLoadedOK = mFaceEmbedding.load();
    mModelsLoaded = faceModelLoadedOK && embeddingModelLoadedOK;
    if (mModelsLoaded)
    {
        LOG_INFO("HTTP Server: 人脸检测器模型与特征提取器模型文件加载完毕，可以进行ai人脸检测");
    }
    else
    {
        LOG_ERROR("HTTP Server: 人脸检测器模型或特征提取器模型文件加载失败！");
    }
    connect(this, &HttpServer::responseReady, this, &HttpServer::onResponseReady, Qt::QueuedConnection);
}

HttpServer::~HttpServer()
{
    close();
    // 清理所有活动的 socket
    const auto sockets = mReadBuffers.keys();
    for (QTcpSocket* socket : sockets)
    {
        if (!socket) continue;
        const qintptr desc = socket->socketDescriptor();
        mSocketsByDesc.remove(desc);
        socket->disconnect(this);
        socket->disconnectFromHost();
        socket->deleteLater();
    }
    mReadBuffers.clear();
    mSocketsByDesc.clear();
    LOG_INFO("HTTP Server已关闭");
}

void HttpServer::incomingConnection(qintptr socketDescriptor)
{
    // 为每个新连接创建一个QTcpSocket对象
    QTcpSocket* socket = new QTcpSocket(this);
    if (socket->setSocketDescriptor(socketDescriptor))
    {
        connect(socket, &QTcpSocket::readyRead, this, &HttpServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &HttpServer::onDisconnected);
        // 为该 socket 初始化缓冲区
        mReadBuffers[socket] = QByteArray();
        mSocketsByDesc[socketDescriptor] = socket;
        LOG_INFO(QString("HTTP Server: 新连接已建立，socket 描述符: %1").arg(socketDescriptor));
    }
    else
    {
        delete socket;
		LOG_ERROR(QString("HTTP Server: 设置 socket 描述符: %1 失败").arg(socketDescriptor));
    }
}
// 状态码转文本
QString HttpServer::reasonPhrase(int statusCode) const
{
    switch (statusCode) 
    {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default:  return "Internal Server Error";
    }
}

bool HttpServer::parseRequestLine(ParseContext& ctx, QByteArray& buffer)
{
    if (buffer.isEmpty()) return false;
    int pos = buffer.indexOf("\r\n");
    if (pos == -1) return false;
    const QByteArray line = buffer.left(pos);
    buffer.remove(0, pos + 2); // 移除已处理的行
	// 解析请求行: method path HTTP/version
	QList<QByteArray> parts = line.split(' ');
	if (parts.size() < 3) 
	{
		LOG_ERROR(QString("HTTP Server: 无效的请求行: %1").arg(QString::fromUtf8(line)));
		ctx.state = PARSE_ERROR;
		return true;
	}
    ctx.method = QString::fromUtf8(parts[0]).trimmed().toUpper();
    QString path = QString::fromUtf8(parts[1]).trimmed();
    ctx.httpVersion = QString::fromUtf8(parts[2]).trimmed().toUpper();
    // 若 path 中包含查询字符串，则解析为 path 和 query
    int qIdx = path.indexOf('?');
    if (qIdx != -1) 
    {
        ctx.path = path.left(qIdx);
        QString queryString = path.mid(qIdx + 1);
        // 解析查询字符串
        QUrlQuery query(queryString);
        const auto items = query.queryItems();
        for (const auto& item : items) 
        {
            ctx.query[item.first] = item.second;
        }
    }
    else ctx.path = path;
	ctx.state = HEADERS; // 更新状态为解析头部
    return true;
}

bool HttpServer::parseHeaders(ParseContext& ctx, QByteArray& buffer)
{
    // 查找行结束符
    int pos = buffer.indexOf("\r\n");
    if (pos == -1) return false;
    const QByteArray line = buffer.left(pos);
    buffer.remove(0, pos + 2); // 移除已处理的行
    // 空行表示头部结束
    if (line.isEmpty())
    {
        if (ctx.contentLength < 0) ctx.contentLength = 0;
		ctx.state = BODY; // 更新状态为解析 body
        return true;
    }
	// 解析键值对
	int colon = line.indexOf(':');
	if (colon == -1) 
	{
		LOG_ERROR(QString("HTTP Server: 无效的请求头: %1").arg(QString::fromUtf8(line)));
		ctx.state = PARSE_ERROR;
		return true;
	}
	QString key = QString::fromUtf8(line.left(colon)).trimmed().toLower();
    QString val = QString::fromUtf8(line.mid(colon + 1)).trimmed();
    ctx.headers[key] = val;
	// 如果是 Content-Length，解析为整数
	if (key == "content-length") 
	{
		bool ok;
		int length = val.toInt(&ok);
		if (ok && length >= 0) 
		{
			ctx.contentLength = length;
		} 
		else 
		{
			LOG_ERROR(QString("HTTP Server: 无效的 Content-Length 值: %1").arg(val));
			ctx.state = PARSE_ERROR;
			return true;
		}
	}
	return true; // 继续解析头部
}

bool HttpServer::parseBody(ParseContext& ctx, QByteArray& buffer)
{   

    // 无 body，直接完成
    if (ctx.contentLength == 0)
    {
        ctx.state = FINISH;
        return true;
    }
    int need = ctx.contentLength - ctx.bodyReceived;
    // 数据不足，将全部数据放入 body，并更新已接收计数
    if (buffer.size() < need) 
    {
        ctx.body.append(buffer);
        ctx.bodyReceived += buffer.size();
        buffer.clear();
        return false;
    }
    // 取出所需数据
    ctx.body.append(buffer.left(need));
    ctx.bodyReceived += need;
    buffer.remove(0, need);
	ctx.state = FINISH; // 更新状态为完成
    return true;
}

// 判断是否保持连接
bool HttpServer::shouldKeepAlive(const ParseContext& ctx) const
{
    const QString conn = ctx.headers.value("connection").trimmed().toLower();
    // HTTP/1.0 默认关闭
    if (ctx.httpVersion == "HTTP/1.0") return conn == "keep-alive";
    // HTTP/1.1 默认持久连接，除非显式要求close
    return conn != "close";
}

bool HttpServer::parseMultipart(const QByteArray& body, const QString& boundary, QString& payloadJson, QByteArray& imageData)
{
    // 边界标记：例如 "----WebKitFormBoundary..."
    QByteArray boundaryBytes = boundary.toUtf8();
    QByteArray delimiter = "--" + boundaryBytes;
    QByteArray endDelimiter = delimiter + "--";
	// 检查 body 是否以边界开始
    int pos = 0;
    int start = body.indexOf(delimiter, pos);
    if (start != 0) 
    {
        LOG_ERROR("Multipart格式错误：未以边界开始");
        return false;
    }
    // 循环遍历每个部分
    while (true) 
    {
        int partStart = body.indexOf(delimiter, pos);
        if (partStart == -1) break;
        int partEnd = body.indexOf(delimiter, partStart + delimiter.size());
        if (partEnd == -1) 
        {
            // 可能是最后一个部分，查找结束边界
            partEnd = body.indexOf(endDelimiter, partStart + delimiter.size());
            if (partEnd == -1) break;
            partEnd += endDelimiter.size(); // 包含结束边界
        }
        QByteArray part = body.mid(partStart, partEnd - partStart);
        // 提取头部和内容
        int headerEnd = part.indexOf("\r\n\r\n");
        if (headerEnd == -1) continue;
        QByteArray headers = part.left(headerEnd);
        QByteArray content = part.mid(headerEnd + 4); // 跳过空行
        // 移除可能的多余尾随换行
        if (content.endsWith("\r\n")) content.chop(2);
        else if (content.endsWith("\n")) content.chop(1);
        // 解析 Content-Disposition 获取 name
        QString name;
        int namePos = headers.indexOf("name=\"");
        if (namePos != -1) 
        {
            int nameStart = namePos + 6;
            int nameEnd = headers.indexOf('"', nameStart);
            if (nameEnd != -1) 
            {
                name = QString::fromUtf8(headers.mid(nameStart, nameEnd - nameStart));
            }
        }
        if (name == "payload") payloadJson = QString::fromUtf8(content);
        else if (name == "image") imageData = content;
        // 更新 pos 到下一个部分
        pos = partEnd;
        // 如果到了结束边界，停止
        if (body.mid(pos, endDelimiter.size()) == endDelimiter) break;
    }
    return !payloadJson.isEmpty();
}

void HttpServer::onReadyRead()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;
    // 创建上下文
    auto& ctx = mParseContexts[socket];
    // 将新数据追加到缓冲区
    mReadBuffers[socket].append(socket->readAll());
    QByteArray& buffer = mReadBuffers[socket];
	// 检查请求数据包是否过大
    if (mReadBuffers[socket].size() > (kMaxBodySize + kMaxHeaderSize))
    {
		LOG_ERROR(QString("HTTP Server: socket:%1请求数据包过大，size=%2")
                    .arg(socket->socketDescriptor()).arg(mReadBuffers[socket].size()));
        QJsonObject res;
        res["error"] = "Payload too large";
        sendResponseByDescriptor(socket->socketDescriptor(), 413, res, false);
        buffer.clear();
        mParseContexts.remove(socket);
        return;
    }
	// 处理所有完整的请求
    while (true)
    {
        switch (ctx.state)
        {
            case REQUEST_LINE:
                if (!parseRequestLine(ctx, buffer)) return;
                break;
            case HEADERS:
                if (!parseHeaders(ctx, buffer)) return;
                break;
            case BODY:
                if (!parseBody(ctx, buffer)) return;
                break;
            case PARSE_ERROR:
            {
                QJsonObject res;
                res["error"] = "Bad Request";
                sendResponseByDescriptor(socket->socketDescriptor(), 400, res, false);
                buffer.clear();
                mParseContexts.remove(socket);
                return;
            }
            case FINISH:
                ctx.keepAlive = shouldKeepAlive(ctx); // 更新 keepAlive 状态
                // 将请求交给线程池处理
                const qintptr desc = socket->socketDescriptor();
                const bool enqueued = ThreadPool::Instance().addTask([this, desc, ctx = std::move(ctx)]() { processRequest(desc, ctx); });
                // 如果线程池已满，返回503错误
                if (!enqueued)
                {
                    QJsonObject res;
                    res["error"] = "Server busy";
                    sendResponseByDescriptor(desc, 503, res, false);        
                    mReadBuffers[socket].clear();  // 清理资源，防止下次重复处理
                    ctx = ParseContext();   // 重置上下文
                    return;
                }
				ctx = ParseContext();   // 重置上下文以处理下一个请求
				break;
        }
    }
}

void HttpServer::onDisconnected()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    const qintptr desc = socket->socketDescriptor();
    mReadBuffers.remove(socket);
    mParseContexts.remove(socket);
    mSocketsByDesc.remove(desc);
    socket->deleteLater();
}

void HttpServer::onResponseReady(qintptr socketDescriptor, int statusCode, const QJsonObject& response, bool keepAlive)
{
    sendResponseByDescriptor(socketDescriptor, statusCode, response, keepAlive);
}

void HttpServer::sendResponseByDescriptor(qintptr socketDescriptor, int statusCode, const QJsonObject& json, bool keepAlive)
{
    QPointer<QTcpSocket> socket = mSocketsByDesc.value(socketDescriptor);
    if (!socket || !socket->isOpen()) return;

    QByteArray body = QJsonDocument(json).toJson(QJsonDocument::Compact);

    QString response = QString("HTTP/1.1 %1 %2\r\n").arg(statusCode).arg(reasonPhrase(statusCode));
    response += "Content-Type: application/json\r\n";
    response += QString("Content-Length: %1\r\n").arg(body.size());
    response += QString("Connection: %1\r\n").arg(keepAlive ? "keep-alive" : "close");
    response += "\r\n";

    socket->write(response.toUtf8());
    socket->write(body);
    socket->flush();

    if (!keepAlive) socket->disconnectFromHost();
}

void HttpServer::processRequest(qintptr socketDescriptor, const ParseContext& ctx)
{
    int statusCode = 200;
    QJsonObject res;

    LOG_INFO(QString("HTTP Request: %1 %2").arg(ctx.method, ctx.path));

    if (ctx.method == "POST" && ctx.path == "/api/device/auth")
    {
        handleDeviceAuth(ctx, statusCode, res);
    }
    else if (ctx.method == "GET" && ctx.path == "/api/employees/sync")
    {
		handleSync(ctx, statusCode, res);
    }
    else if (ctx.method == "POST" && ctx.path == "/api/attendance/upload")
    {
        handleUpload(ctx, statusCode, res);
    }
    else if (ctx.method == "POST" && ctx.path == "/api/ai/recognize")
    {
        handleRecognizeFace(ctx, statusCode, res);
    }
    else
    {
        statusCode = 404;
        res["error"] = "Not Found";
    }
	// 将响应发送回主线程，由主线程处理 socket 写入
    emit responseReady(socketDescriptor, statusCode, res, ctx.keepAlive);
}

JwtUtil::JwtVerifyResult HttpServer::checkAuth(const ParseContext& ctx, QJsonObject& claims)
{
    QString auth = ctx.headers.value("authorization");
    if (auth.startsWith("Bearer ", Qt::CaseInsensitive))
    {
        const QString token = auth.mid(7).trimmed();
        return JwtUtil::verifyToken(token, claims);
    }
    return JwtUtil::JwtVerifyResult::ERROR;
}

void HttpServer::handleDeviceAuth(const ParseContext& ctx, int& statusCode, QJsonObject& res)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(ctx.body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
    {
		LOG_ERROR(QString("handleDeviceAuth: 无效的JSON请求体: %1").arg(QString::fromUtf8(ctx.body)));
        statusCode = 400;
        res["error"] = "Invalid JSON";
        return;
    }

    const QJsonObject obj = doc.object();
    const QString deviceId = obj.value("deviceId").toString().trimmed();
    const QString deviceSecret = obj.value("deviceSecret").toString();
    if (deviceId.isEmpty() || deviceSecret.isEmpty())
    {
        LOG_ERROR(QString("handleDeviceAuth: 缺少 deviceId 或 deviceSecret, deviceId='%1', deviceSecret='%2'")
			        .arg(deviceId, deviceSecret));
        statusCode = 400;
        res["error"] = "Missing deviceId or deviceSecret";
        return;
    }

    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    DeviceInfo device;
    if (!dbManager.authenticateDevice(db, deviceId, deviceSecret, device))
    {
        statusCode = 401;
        res["error"] = "Invalid device credentials";
        return;
    }
    LOG_INFO(QString("handleDeviceAuth: 设备认证成功, deviceId='%1', deviceName='%2'")
                .arg(device.deviceId, device.deviceName));
    QJsonObject payload;
    payload["sub"] = device.deviceId;
    payload["type"] = "device";
    payload["role"] = "device";
    payload["deviceId"] = device.deviceId;
    payload["deviceName"] = device.deviceName;
    statusCode = 200;
    res["token"] = JwtUtil::generateToken(payload, 24 * 3600);
	res["msg"] = "Device authenticated successfully";
}

void HttpServer::handleSync(const ParseContext& ctx, int& statusCode, QJsonObject& res)
{
    QJsonObject claims;
    JwtUtil::JwtVerifyResult result = checkAuth(ctx, claims);
    if (result == JwtUtil::JwtVerifyResult::ERROR)
    {
		LOG_ERROR(QString("handleSync: 设备认证失败, Authorization header='%1'").arg(ctx.headers.value("authorization")));
        statusCode = 401;
        res["error"] = "Unauthorized";
        return;
    }
    else if (result == JwtUtil::JwtVerifyResult::Expired)
    {
		LOG_ERROR(QString("handleSync: 设备认证失败, Token expired, Authorization header='%1'").arg(ctx.headers.value("authorization")));
        statusCode = 401;
        res["error"] = "Token expired";
        return;
    }
    // 2. 解析 lastSyncTime 查询参数（假设 ctx.query 为 QMap<QString, QString>）
    QString lastSyncTimeStr = ctx.query.value("lastSyncTime");
    QDateTime lastSyncTime;
    if (!lastSyncTimeStr.isEmpty())
    {
        lastSyncTime = QDateTime::fromString(lastSyncTimeStr, Qt::ISODate);
        if (!lastSyncTime.isValid())
        {
            LOG_WARN(QString("handleSync: 无效的 lastSyncTime 格式 '%1'，将作为首次同步处理").arg(lastSyncTimeStr));
            // 无效时间则视为首次同步（不进行过滤）
            lastSyncTime = QDateTime(); // 无效时间
        }
    }

    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    QList<EmployeeSyncInfo> syncInfo;
    QList<qint64> deletedList;
    bool success = false;
    if (lastSyncTime.isValid()) 
    {
        const bool flag1 = dbManager.findForSyncAfter(db, lastSyncTime, syncInfo);
        const bool flag2 = dbManager.findDeletedEmployeeForSync(db, lastSyncTime, deletedList);
        success = flag1 && flag2;
    }
    else 
    {
        success = dbManager.findAllForSync(db, syncInfo);
    }
    if (success)
    {
		LOG_INFO(QString("handleSync: 成功获取 %1 条员工同步信息").arg(syncInfo.size()));
        QJsonArray employees;
        for (const auto& info : syncInfo)
        {
            QJsonObject syncJson;
            syncJson["employeeId"] = QString::number(info.employeeId);
            syncJson["employeeName"] = info.name;
            syncJson["department"] = info.department;
			syncJson["feature"] = QString::fromLatin1(info.featureBlob.toBase64());
			syncJson["updatedAt"] = info.updatedAt.toString(Qt::ISODate);
			syncJson["createdAt"] = info.createdAt.toString(Qt::ISODate);
            employees.append(syncJson);
        }
        QJsonArray deletedIds;
        for (qint64 id : deletedList)
        {
            deletedIds.append(QString::number(id));
        }
        statusCode = 200;
        res["employees"] = employees;
        res["deletedList"] = deletedIds;
		res["lastSyncTime"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    }
    else
    {
		LOG_ERROR("handleSync: 数据库查询失败");
        statusCode = 500;
        res["error"] = "Database error";
    }
}

void HttpServer::handleUpload(const ParseContext& ctx, int& statusCode, QJsonObject& res)
{
    QJsonObject claims;
    JwtUtil::JwtVerifyResult result = checkAuth(ctx, claims);
    if (result == JwtUtil::JwtVerifyResult::ERROR)
    {
		LOG_ERROR(QString("handleUpload: 设备认证失败, Authorization header='%1'").arg(ctx.headers.value("authorization")));
        statusCode = 401;
        res["error"] = "Unauthorized";
        return;
    }
    else if (result == JwtUtil::JwtVerifyResult::Expired)
    {
		LOG_ERROR(QString("handleUpload: 设备认证失败, Token expired, Authorization header='%1'").arg(ctx.headers.value("authorization")));
        statusCode = 401;
        res["error"] = "Token expired";
        return;
    }
    // 获取 Content-Type 和 boundary
    QString contentType = ctx.headers.value("content-type");
    if (!contentType.startsWith("multipart/form-data")) 
    {
		LOG_ERROR(QString("handleUpload: Content-Type 不是 multipart/form-data, Content-Type='%1'").arg(contentType));
        statusCode = 400;
        res["error"] = "Expected multipart/form-data";
        return;
    }
    QString boundary;
    int idx = contentType.indexOf("boundary=");
    if (idx != -1) 
    {
        boundary = contentType.mid(idx + 9).trimmed();
        // 如果边界带引号，去掉
        if (boundary.startsWith('"') && boundary.endsWith('"')) 
        {
            boundary = boundary.mid(1, boundary.size() - 2);
        }
    }
    if (boundary.isEmpty()) 
    {
		LOG_ERROR("handleUpload: Content-Type 缺少 boundary 参数");
        statusCode = 400;
        res["error"] = "Missing boundary in Content-Type";
        return;
    }
    // 解析 multipart
    QString payloadJson;
    QByteArray imageData;
    if (!parseMultipart(ctx.body, boundary, payloadJson, imageData)) 
    {
		LOG_ERROR("handleUpload: 解析 multipart/form-data 失败");
        statusCode = 400;
        res["error"] = "Failed to parse multipart data";
        return;
    }
    // 解析 payload JSON
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(payloadJson.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) 
    {
		LOG_ERROR(QString("handleUpload: 无效的 payload JSON, error=%1").arg(err.errorString()));
        statusCode = 400;
        res["error"] = "Invalid payload JSON";
        return;
    }
    QJsonObject payload = doc.object();
    // 提取必要字段
    qint64 employeeId = payload.value("employeeId").toVariant().toLongLong();
    QString employeeName = payload.value("employeeName").toString();
    QString department = payload.value("department").toString();
    QDateTime checkTime = QDateTime::fromString(payload.value("checkTime").toString(), Qt::ISODate);
    if (!checkTime.isValid()) 
    {
        // 如果没有提供，使用当前时间
        checkTime = QDateTime::currentDateTime();
    }
	// 检查必填字段是否存在
    if (employeeId <= 0 || employeeName.isEmpty()) 
    {
        LOG_ERROR(QString("handleUpload: 缺少必填字段, employeeId=%1, employeeName='%2'")
			.arg(employeeId).arg(employeeName));
        statusCode = 400;
        res["error"] = "Missing required fields: employeeId, employeeName";
        return;
    }
    // 保存图片（如果有）
    QString savedImagePath;
    if (!imageData.isEmpty()) 
    {
        // 创建存储目录（可配置）
        QString imageDir = QCoreApplication::applicationDirPath() + "/attendance_images";
        QDir dir;
        if (!dir.exists(imageDir)) 
        {
            if (!dir.mkpath(imageDir)) 
            {
                LOG_ERROR("无法创建图片存储目录: " + imageDir);
                statusCode = 500;
                res["error"] = "Failed to create image directory";
                return;
            }
        }
        // 生成文件名：employeeId_时间戳.jpg
        QString fileName = QString("%1_%2.jpg").arg(employeeId).arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"));
        QString fullPath = QDir(imageDir).filePath(fileName);
        QFile file(fullPath);
        if (!file.open(QIODevice::WriteOnly)) 
        {
            LOG_ERROR("无法写入图片文件: " + fullPath);
            statusCode = 500;
            res["error"] = "Failed to save image";
            return;
        }
        file.write(imageData);
        file.close();
        savedImagePath = fullPath;  // 存储绝对路径或相对路径均可
    }
    // 插入考勤记录到数据库
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    AttendanceInfo attInfo;
    attInfo.employeeId = employeeId;
    attInfo.employeeName = employeeName;
    attInfo.department = department;
    attInfo.checkTime = checkTime;
    attInfo.imagePath = savedImagePath;
    if (!dbManager.insertAttendance(db, attInfo)) 
    {
        LOG_ERROR(QString("handleUpload: 插入考勤记录失败, employeeId=%1, employeeName='%2'")
			        .arg(employeeId).arg(employeeName));
        statusCode = 500;
        res["error"] = "Failed to save attendance record";
        return;
    }
    // 成功响应
    LOG_INFO(QString("handleUpload: 考勤记录上传成功, employeeId=%1, employeeName='%2'")
		        .arg(employeeId).arg(employeeName));
    statusCode = 200;
    res["msg"] = "Attendance uploaded successfully";
}

void HttpServer::handleRecognizeFace(const ParseContext& ctx, int& statusCode, QJsonObject& res)
{
    QJsonObject claims;
    JwtUtil::JwtVerifyResult result = checkAuth(ctx, claims);
    if (result == JwtUtil::JwtVerifyResult::ERROR)
    {
		LOG_ERROR(QString("handleRecognizeFace: 设备认证失败, Authorization header='%1'").arg(ctx.headers.value("authorization")));
        statusCode = 401;
        res["error"] = "Unauthorized";
        return;
    }
    else if (result == JwtUtil::JwtVerifyResult::Expired)
    {
		LOG_ERROR(QString("handleRecognizeFace: 设备认证失败, Token expired, Authorization header='%1'").arg(ctx.headers.value("authorization")));    
        statusCode = 401;
        res["error"] = "Token expired";
        return;
    }
	// 解析请求体 JSON
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(ctx.body, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
    {
		LOG_ERROR(QString("handleRecognizeFace: 无效的JSON请求体: %1").arg(QString::fromUtf8(ctx.body)));
        statusCode = 400;
        res["error"] = "Invalid JSON";
        return;
    }
	// 提取 embedding 数组
    const QJsonArray embArray = doc.object().value("embedding").toArray();
    if (embArray.isEmpty())
    {
		LOG_ERROR("handleRecognizeFace: 请求体缺少 'embedding' 字段或为空");
        statusCode = 400;
        res["error"] = "Invalid request payload, missing 'embedding'";
        return;
    }
	// 将 QJsonArray 转换为 QVector<float>
    QVector<float> embedding;
    embedding.reserve(embArray.size());
    for (const QJsonValue& value : embArray)
    {
        if (!value.isDouble())
        {
			LOG_ERROR("handleRecognizeFace: embedding 数组包含非数值元素");
            statusCode = 400;
            res["error"] = "Embedding must be a numeric array";
            return;
        }
        embedding.append(static_cast<float>(value.toDouble()));
    }
	// 查询数据库中的所有人脸特征
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    QList<FaceInfo> features;
    if (!dbManager.findAllFaceFeatures(db, features))
    {
		LOG_ERROR("handleRecognizeFace: 查询数据库人脸特征失败");
        statusCode = 500;
        res["error"] = "Database error";
        return;
    }
	// 计算相似度，找到最匹配的员工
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
	// 构建响应
    res["type"] = "recognize_result";
    res["ok"] = true;
    if (bestMatchId != -1 && maxSimilarity > 0.65)
    {
        EmployeeInfo info;
        if (dbManager.findEmployeeByEmployeeId(db, bestMatchId, info))
        {
            LOG_INFO(QString("handleRecognizeFace: 匹配到员工, employeeId=%1, name='%2', department='%3', similarity=%4")
				.arg(info.employeeId).arg(info.name, info.department).arg(maxSimilarity));
            statusCode = 200;
            res["matched"] = true;
            res["msg"] = "Success";
            res["employeeId"] = QString::number(info.employeeId);
            res["name"] = info.name;
            res["department"] = info.department;
            return;
        }
        else
        {
            LOG_ERROR("handleSync: 数据库查询失败");
            statusCode = 500;
            res["error"] = "Database error";
            return;
        }
    }
    LOG_INFO(QString("handleRecognizeFace: 未匹配到员工, maxSimilarity=%1").arg(maxSimilarity));
    statusCode = 200;
    res["matched"] = false;
    res["msg"] = "Unknown Face";
    res["employeeId"] = "Unknown";
}
