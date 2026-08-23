#include "AIAnalysisManager.h"

using namespace QXlsx;
const QString AIAnalysisManager::API_URL = "https://api.deepseek.com/v1/chat/completions";
const QString AIAnalysisManager::MODEL_NAME = "deepseek-v4-flash";
const int AIAnalysisManager::DEFAULT_DAYS_BACK = 30;

AIAnalysisManager::AIAnalysisManager(QObject *parent): QObject(parent), mNetworkManager(new QNetworkAccessManager(this)), mBusy(false), mMaxHistorySize(20)
{
    connect(mNetworkManager, &QNetworkAccessManager::finished, this, &AIAnalysisManager::onReplyFinished);
}

// 加载deepseekAPI和考勤规则
void AIAnalysisManager::loadSettings()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    mDeepSeekKey = env.value("DEEPSEEK_API");
    mAttendancRule = "考勤打卡的统计规则如下：\n"
                     "1. 上班签到时间为早上9:00 - 9:30，下班签退时间为下午6:00 - 6:30，不符合则按照迟到或早退统计；\n"
                     "2. 如果一天之内只进行了一次打卡，则按照缺卡统计；\n"
                     "3. 一周内上五休二，星期一至星期五为工作时间，周末为休息时间，如果周末有打卡记录则按加班统计，且计入加班时长；\n"
                     "4. 下午6:30过后开始统计加班，按照小时计算，不满30分钟不计算加班，每满30分钟按0.5小时计算加班时长；\n"
                     "5. 统计结果需包含正常出勤天数、迟到早退次数、缺卡次数、加班天数与加班时长；\n"
                     "6. 请根据以上规则对提供的考勤记录进行分析，列出相应的数据比例，并给出清晰的统计结果。";
    LOG_INFO("[AIAnalysisManager]: 已加载考勤规则和API密钥");
}

void AIAnalysisManager::sendQuestion(const QString &question)
{
    if (question.isEmpty())
    {
		LOG_ERROR("[AIAnalysisManager]: 用户问题为空，无法发送请求");
        emit errorOccurred("问题不能为空");
        return;
    }
    if (mDeepSeekKey.isEmpty())
    {
		LOG_ERROR("[AIAnalysisManager]: 未设置 DEEPSEEK_API 环境变量，无法发送请求");
        emit errorOccurred("未设置 DEEPSEEK_API 环境变量");
        return;
    }
    if (mBusy)
    {
        emit aiMessageReady("当前正在处理上一个请求，请稍后再试");
        return;
    }
    // 将用户问题加入历史（作为 user 消息）
    mConversationHistory.append(QJsonObject{{"role", "user"}, {"content", question}});
    trimHistory();
    QJsonArray messages;
    // 系统提示（只包含规则，不包含具体记录）
    messages.append(QJsonObject{{"role", "system"}, {"content", buildSystemPrompt()}});
    // 添加历史消息（包含用户问题及之前的对话）
    for (const auto &msg : mConversationHistory)
    {
        messages.append(msg);
    }
    // 清理上一次流式状态
    mStreamBuffer.clear();
    mCurrentAIResponse.clear();
    mToolCallAccumulators.clear();
    mHasToolCall = false;
    mStreamDone = false;
    mBusy = true;
    // 发送stream=true请求
    sendStreamRequest(messages, StreamStage::InitialRequest,true);
	LOG_INFO(QString("[AIAnalysisManager]: 已发送问题到 DeepSeek API: %1").arg(question));
}

void AIAnalysisManager::clearHistory()
{
    mConversationHistory.clear();
    mBusy = false;
	LOG_INFO("[AIAnalysisManager]: 已清空对话历史");
}

void AIAnalysisManager::onReadyRead()
{
    if (!mCurrentReply) return;
    // 把本次收到的数据加入缓冲区
    mStreamBuffer += mCurrentReply->readAll();
    // DeepSeek SSE通常使用CRLF, 统一转换成LF
    mStreamBuffer.replace("\r\n","\n");
    // 一个SSE事件以空行分隔
    while (true)
    {
        int pos = mStreamBuffer.indexOf("\n\n");
        if (pos == -1)
        {
            // 数据还不完整
            break;
        }
        QByteArray event = mStreamBuffer.left(pos);
        mStreamBuffer.remove(0, pos + 2);
        if (!event.trimmed().isEmpty())
        {
            processSSEEvent(event);
        }
        if (mStreamDone) break;
    }
}

// HTTP请求结束
void AIAnalysisManager::onReplyFinished(QNetworkReply *reply)
{
    // 只处理当前Reply
    if (reply != mCurrentReply)
    {
        reply->deleteLater();
        return;
    }
    // 网络错误
    if (reply->error() != QNetworkReply::NoError)
    {
        QString error = reply->errorString();
        LOG_ERROR(QString("[AIAnalysisManager]: 网络错误: %1").arg(error));
        emit errorOccurred(error);
        mBusy = false;
        mCurrentReply = nullptr;
        reply->deleteLater();
        return;
    }
    // 如果服务器没有发送[DONE], 但是HTTP已经结束,尝试处理剩余数据
    if (!mStreamDone)
    {
        if (!mStreamBuffer.isEmpty())
        {
            QByteArray remaining = mStreamBuffer.trimmed();
            if (!remaining.isEmpty())
            {
                processSSEEvent(remaining);
            }
        }
        // 如果仍然没有DONE
        if (!mStreamDone)
        {
            finishCurrentStream();
        }
    }
    mCurrentReply = nullptr;
    reply->deleteLater();
}

void AIAnalysisManager::sendStreamRequest(const QJsonArray &messages, StreamStage stage, bool includeTools)
{
    // 如果存在旧Reply
    if (mCurrentReply)
    {
        mCurrentReply->disconnect(this);
        mCurrentReply->deleteLater();
        mCurrentReply = nullptr;
    }
    // 创建HTTP请求
    QNetworkRequest request;
    request.setUrl(QUrl(API_URL));
    request.setHeader( QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader( "Authorization", QString("Bearer %1").arg(mDeepSeekKey).toUtf8());
    // 构造JSON
    QJsonObject body;
    body["model"] = MODEL_NAME;
    body["stream"] = true;
    body["messages"] = messages;
    if (includeTools)
    {
        body["tools"] = buildTools();
        body["tool_choice"] = "auto";
    }
    QJsonDocument doc(body);
    // 保存当前阶段
    mCurrentStage = stage;
    mStreamBuffer.clear();
    mStreamDone = false;
    // POST
    mCurrentReply = mNetworkManager->post(request,doc.toJson(QJsonDocument::Compact));
    connect(mCurrentReply, &QNetworkReply::readyRead, this, &AIAnalysisManager::onReadyRead);
}

void AIAnalysisManager::processSSEEvent(const QByteArray &event)
{
    const QList<QByteArray> lines = event.split('\n');
    for (const QByteArray &line : lines)
    {
        QByteArray trimmed = line.trimmed();
        if (!trimmed.startsWith("data:")) continue;
        QByteArray data = trimmed.mid(QByteArray("data:").size()).trimmed();
        if (data.isEmpty()) continue;
        processSSEData(data);
        if (mStreamDone) return;
    }
}

void AIAnalysisManager::processSSEData(const QByteArray &data)
{
    // 流结束
    if (data == "[DONE]")
    {
        mStreamDone = true;
        finishCurrentStream();
        return;
    }
    // JSON解析
    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        LOG_ERROR(QString("[AIAnalysisManager]: SSE JSON解析失败: %1").arg(parseError.errorString()));
        return;
    }
    QJsonObject root = doc.object();
    // API错误
    if (root.contains("error"))
    {
        QString error = root["error"].toObject()["message"].toString();
        LOG_ERROR(QString("[AIAnalysisManager]: API错误: %1").arg(error));
        emit errorOccurred(error);
        mStreamDone = true;
        mBusy = false;
        return;
    }
    QJsonArray choices = root["choices"].toArray();
    if (choices.isEmpty()) return;
    QJsonObject choice = choices.first().toObject();
    QJsonObject delta = choice["delta"].toObject();
    // 普通文本
    QString content = delta["content"].toString();
    if (!content.isEmpty())
    {
        mCurrentAIResponse += content;
        emit aiMessageChunk(content);
    }
    // Tool Calls
    QJsonArray toolCalls = delta["tool_calls"].toArray();
    if (!toolCalls.isEmpty())
    {
        mHasToolCall = true;
        for (const QJsonValue &value :toolCalls)
        {
            QJsonObject toolCall = value.toObject();
            int index = toolCall["index"].toInt();
            ToolCallAccumulator &acc = mToolCallAccumulators[index];

            QString id = toolCall["id"].toString();
            if (!id.isEmpty()) acc.id = id;

            QString type = toolCall["type"].toString();
            if (!type.isEmpty()) acc.type = type;

            QJsonObject function = toolCall["function"].toObject();
            QString name = function["name"].toString();
            if (!name.isEmpty()) acc.name = name;

            QString arguments = function["arguments"].toString();
            if (!arguments.isEmpty())
            {
                acc.arguments += arguments;
            }
        }
    }
    // finish_reason
    QString finishReason = choice["finish_reason"].toString();
    if (!finishReason.isEmpty())
    {
        LOG_INFO(QString( "[AIAnalysisManager]: finish_reason = %1").arg(finishReason));
    }
}

void AIAnalysisManager::finishCurrentStream()
{
    // Tool Calling
    if (mHasToolCall && !mToolCallAccumulators.isEmpty())
    {
        processToolCalls();
        return;
    }
    // 普通AI回答
    QString content = mCurrentAIResponse.trimmed();

    if (!content.isEmpty())
    {
        // 保存AI回答到历史
        mConversationHistory.append(QJsonObject{ {"role", "assistant"}, {"content", content} });
        trimHistory();
        LOG_INFO(QString( "[AIAnalysisManager]: AI回复内容: %1").arg(content));
    }
    else
    {
        LOG_ERROR("[AIAnalysisManager]: AI未返回有效内容");
    }
    // 请求结束
    mBusy = false;
    mCurrentStage = StreamStage::None;
    emit aiMessageFinished();
}

QJsonArray AIAnalysisManager::buildTools() const
{
    QJsonArray tools;
    // 工具函数1：queryAttendance
    QJsonObject function1;
    function1["name"] = "queryAttendance";
    function1["description"] = "根据员工编号、姓名、部门、时间范围查询考勤记录。如果用户没有明确指定某个参数，该参数可以为空。";
    QJsonObject parameters1;
    parameters1["type"] = "object";
    QJsonObject properties1;
    properties1["employee_keyword"] = QJsonObject{
        {"type", "string"},
        {"description", "员工的关键词，可以是编号或姓名，如'1001'、'张三'等。如果未指定则为空。"}
    };
    properties1["department"] = QJsonObject{
        {"type", "string"},
        {"description", "部门名称，如'技术部'。如果未指定则为空。"}
    };
    properties1["start_time"] = QJsonObject{
        {"type", "string"},
        {"format", "date-time"},
        {"description", "开始时间，格式 YYYY-MM-DD 或 ISO 8601。如果未指定，默认为30天前。"}
    };
    properties1["end_time"] = QJsonObject{
        {"type", "string"},
        {"format", "date-time"},
        {"description", "结束时间，格式 YYYY-MM-DD 或 ISO 8601。如果未指定，默认为当前时间。"}
    };
    parameters1["properties"] = properties1;
    function1["parameters"] = parameters1;
    QJsonObject tool1;
    tool1["type"] = "function";
    tool1["function"] = function1;
    tools.append(tool1);

    // 工具函数2：generateReport
    QJsonObject function2;
    function2["name"] = "generateReport";
    function2["description"] = "根据员工编号、姓名、部门、时间范围生成考勤报表（Excel格式）。当用户确认需要导出报表时调用此工具。";
    QJsonObject parameters2;
    parameters2["type"] = "object";
    QJsonObject properties2;
    properties2["employee_keyword"] = QJsonObject{
        {"type", "string"},
        {"description", "员工编号或姓名（可选，若提供则只生成该员工的报表）"}
    };
    properties2["department"] = QJsonObject{
        {"type", "string"},
        {"description", "部门名称（可选，若提供则只生成该部门的报表）"}
    };
    properties2["start_time"] = QJsonObject{
        {"type", "string"},
        {"format", "date-time"},
        {"description", "报表统计开始时间（可选）"}
    };
    properties2["end_time"] = QJsonObject{
        {"type", "string"},
        {"format", "date-time"},
        {"description", "报表统计结束时间（可选）"}
    };
    parameters2["properties"] = properties2;
    function2["parameters"] = parameters2;
    QJsonObject tool2;
    tool2["type"] = "function";
    tool2["function"] = function2;
    tools.append(tool2);

    return tools;
}

QString AIAnalysisManager::buildSystemPrompt() const
{
    QString prompt = mAttendancRule + "\n\n";
    prompt += "重要：当前年份是 2026 年。当用户只指定了月份（如“7月”）而没有指定年份时，"
              "请默认使用当前年份（2026年）来构建查询时间范围。"
              "如果用户明确指定了年份，则使用用户指定的年份。\n\n";
    prompt += "当用户提出查询请求时，请使用 queryAttendance 工具获取具体数据，然后根据数据进行统计分析。";
    prompt += "当用户提出生成报表请求时，请使用 generateReport 工具获取具体数据，然后根据数据进行生成对应的execl文件。";
    prompt += "\n如果用户问题与考勤无关，请直接回复：“抱歉，我只能回答考勤相关问题。”";
    prompt += "\n如果用户提供的信息不足（例如只说了“分析考勤”），请追问用户提供员工姓名或部门及时间范围。";
    return prompt;
}

void AIAnalysisManager::processToolCalls()
{
    QJsonArray toolCalls;
    for (auto it =mToolCallAccumulators.constBegin();it != mToolCallAccumulators.constEnd(); ++it)
    {
        const ToolCallAccumulator &acc = it.value();
        QJsonObject function;
        function["name"] = acc.name;
        function["arguments"] = acc.arguments;
        QJsonObject toolCall;
        toolCall["id"] = acc.id;
        toolCall["type"] = acc.type.isEmpty() ? "function" : acc.type;
        toolCall["function"] = function;
        toolCalls.append(toolCall);
    }
    // 把AI的tool_calls消息保存到历史
    QJsonArray historyToolCalls;
    for (const QJsonValue &value : toolCalls)
    {
        historyToolCalls.append(value);
    }
    QJsonObject assistantMessage;
    assistantMessage["role"] = "assistant";
    assistantMessage["tool_calls"] = historyToolCalls;
    mConversationHistory.append(assistantMessage);
    trimHistory();
    // 获取原始用户问题
    QString originalQuestion;
    for (int i = mConversationHistory.size() - 1; i >= 0; --i)
    {
        if (mConversationHistory[i]["role"].toString() == "user")
        {
            originalQuestion = mConversationHistory[i]["content"].toString();
            break;
        }
    }
    handleToolCalls(toolCalls, originalQuestion);
}

void AIAnalysisManager::handleToolCalls(const QJsonArray &toolCalls, const QString &originalQuestion)
{
    if (toolCalls.isEmpty())
    {
        LOG_ERROR("[AIAnalysisManager]: 空的工具调用");
        emit aiMessageReady("空的工具调用");
        mBusy = false;
        return;
    }
    QJsonObject toolCall = toolCalls[0].toObject();
    QString toolCallId = toolCall["id"].toString();
    QJsonObject func = toolCall["function"].toObject();
    QString name = func["name"].toString();
    // 解析参数
    QString argsStr = func["arguments"].toString();
    QJsonParseError parseError;
    QJsonDocument paramsDoc = QJsonDocument::fromJson(argsStr.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        LOG_ERROR(QString("解析工具参数失败: %1").arg(parseError.errorString()));
        sendErrorToolRequest(toolCallId, "解析参数失败");
        return;
    }
    QJsonObject params = paramsDoc.object();
    if (name == "queryAttendance")
    {
        QList<AttendanceInfo> records;
        if(!queryAttendanceRecords(params, records, toolCallId)) return;
        // 发送最终的分析请求
        sendAnalysisRequest(records, toolCallId);
    }
    else if (name == "generateReport")
    {
        QList<AttendanceInfo> records;
        if(!queryAttendanceRecords(params, records, toolCallId)) return;
        // 调用报表生成函数
        QString reportPath = generateReportFile(records);
        // 发起最终的报告生成请求
        sendReportRequest(reportPath, toolCallId);
    }
    else
    {
        LOG_ERROR(QString("[AIAnalysisManager]: 未知的工具调用: %1").arg(name));
        emit aiMessageReady("未知的工具调用: " + name);
        mBusy = false;
    }
}

void AIAnalysisManager::sendErrorToolRequest(const QString &toolCallId, const QString &errorMsg)
{
    QJsonObject errorObj;
    errorObj["error"] = errorMsg;
    QJsonDocument errorDoc(errorObj);
    QString errorContent = QString::fromUtf8(errorDoc.toJson(QJsonDocument::Compact));

    QJsonObject toolMessage;
    toolMessage["role"] = "tool";
    toolMessage["tool_call_id"] = toolCallId;
    toolMessage["content"] = errorContent;
    mConversationHistory.append(toolMessage);
    trimHistory();
    QJsonArray messages;
    // 系统提示（只包含规则，不包含具体记录）
    messages.append(QJsonObject{{"role", "system"}, {"content", buildSystemPrompt()}});
    // 添加历史消息（包含用户问题及之前的对话）
    for (const auto &msg : mConversationHistory)
    {
        messages.append(msg);
    }
    // 构造第二次请求
    mCurrentAIResponse.clear();
    mToolCallAccumulators.clear();
    mHasToolCall = false;
    mStreamDone = false;
    sendStreamRequest(messages, StreamStage::AnalysisRequest, false);
}

void AIAnalysisManager::sendAnalysisRequest(const QList<AttendanceInfo> &records, const QString &toolCallId)
{
    // 准备工具调用结果（tool response）
    QJsonArray resultArray;
    for (const auto &rec : records)
    {
        QJsonObject obj;
        obj["employee_id"] = rec.employeeId;
        obj["employee_name"] = rec.employeeName;
        obj["department"] = rec.department;
        obj["check_time"] = rec.checkTime.toString(Qt::ISODate);
        resultArray.append(obj);
    }
    QJsonDocument resultDoc(resultArray);
    QString resultStr = QString::fromUtf8(resultDoc.toJson(QJsonDocument::Compact));
    // 构造 tool 响应消息（role: tool）
    QJsonObject toolMessage;
    toolMessage["role"] = "tool";
    toolMessage["tool_call_id"] = toolCallId;
    toolMessage["content"] = resultStr;
    // 将 tool 消息加入历史
    mConversationHistory.append(toolMessage);
    trimHistory();
    QJsonArray messages;
    // 系统提示（只包含规则，不包含具体记录）
    messages.append(QJsonObject{{"role", "system"}, {"content", buildSystemPrompt()}});
    // 添加历史消息（包含用户问题及之前的对话）
    for (const auto &msg : mConversationHistory)
    {
        messages.append(msg);
    }
    // 构造第二次请求
    mCurrentAIResponse.clear();
    mToolCallAccumulators.clear();
    mHasToolCall = false;
    mStreamDone = false;
    sendStreamRequest(messages, StreamStage::AnalysisRequest, false);
}

void AIAnalysisManager::sendReportRequest(const QString &reportPath, const QString &toolCallId)
{
    // 构造工具响应
    QJsonObject resultObj;
    if (!reportPath.isEmpty())
    {
        resultObj["status"] = "success";
        resultObj["file_path"] = reportPath;
        resultObj["message"] = "报表已生成，文件路径：" + reportPath;
    }
    else
    {
        resultObj["status"] = "fail";
        resultObj["message"] = "生成报表失败，请检查参数或日志";
    }
    QJsonDocument resultDoc(resultObj);
    QString resultStr = QString::fromUtf8(resultDoc.toJson(QJsonDocument::Compact));
    QJsonObject toolMessage;
    toolMessage["role"] = "tool";
    toolMessage["tool_call_id"] = toolCallId;
    toolMessage["content"] = resultStr;
    mConversationHistory.append(toolMessage);
    trimHistory();
    QJsonArray messages;
    // 系统提示（只包含规则，不包含具体记录）
    messages.append(QJsonObject{{"role", "system"}, {"content", buildSystemPrompt()}});
    // 添加历史消息（包含用户问题及之前的对话）
    for (const auto &msg : mConversationHistory)
    {
        messages.append(msg);
    }
    // 构造第二次请求
    mCurrentAIResponse.clear();
    mToolCallAccumulators.clear();
    mHasToolCall = false;
    mStreamDone = false;
    sendStreamRequest(messages, StreamStage::AnalysisRequest, false);
}

bool AIAnalysisManager::queryAttendanceRecords(const QJsonObject &params, QList<AttendanceInfo> &records, const QString &toolCallId)
{
    queryRange range;
    range.keyword = params["employee_keyword"].toString();
    range.dept = params["department"].toString();
    range.start = parseDateTime(params["start_time"].toString());
    range.end = parseDateTime(params["end_time"].toString());
    if (!range.start.isValid()) range.start = QDateTime::currentDateTime().addDays(-DEFAULT_DAYS_BACK);
    if (!range.end.isValid()) range.end = QDateTime::currentDateTime();
    // 执行查询
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isOpen())
    {
        LOG_ERROR("[AIAnalysisManager]: 数据库连接失败");
        sendErrorToolRequest(toolCallId, "数据库连接失败");
        return false;
    }
    DatabaseManager dbManager;
    if (!dbManager.findAttendanceRecords(db, range, records))
    {
        LOG_ERROR("[AIAnalysisManager]: 查询考勤记录失败");
        sendErrorToolRequest(toolCallId, "查询考勤记录失败");
        return false;
    }
    return true;
}

QString AIAnalysisManager::generateReportFile(const QList<AttendanceInfo> &records)
{
    if (records.isEmpty())
    {
        LOG_ERROR("[AIAnalysisManager]: 记录为空，无法生成报表");
        return QString();
    }

    // 1. 准备保存路径（放在系统临时目录，文件名包含时间戳）
    QString appDir = QCoreApplication::applicationDirPath();
    QString reportDir = appDir + "/reports";
    QDir dir;
    if (!dir.exists(reportDir))
    {
        if (!dir.mkpath(reportDir))
        {
            LOG_ERROR(QString("[AIAnalysisManager]: 无法创建报表目录: %1").arg(reportDir));
            return QString();
        }
    }
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    QString fileName = QString("考勤报表_%1.xlsx").arg(timestamp);
    QString savePath = reportDir + "/" + fileName;
    // 2. 创建 Excel 文档
    QXlsx::Document xlsx;

    // ----- 2.1 第一个工作表：明细数据 -----
    xlsx.addSheet("考勤明细");
    // 表头（加粗、背景色）
    QStringList headers = {"序号", "员工ID", "员工姓名", "部门", "打卡时间"};
    int colCount = headers.size();
    QXlsx::Format headerFormat;
    headerFormat.setFontBold(true);
    headerFormat.setPatternBackgroundColor(QColor(200, 200, 200));
    for (int col = 0; col < colCount; ++col)
    {
        xlsx.write(1, col + 1, headers[col], headerFormat);
    }
    // 填充数据行
    int row = 2;
    for (const AttendanceInfo &rec : records)
    {
        xlsx.write(row, 1, row - 1);   // 序号
        xlsx.write(row, 2, rec.employeeId);
        xlsx.write(row, 3, rec.employeeName);
        xlsx.write(row, 4, rec.department);
        // 格式化打卡时间
        QString timeStr = rec.checkTime.toString("yyyy-MM-dd HH:mm:ss");
        xlsx.write(row, 5, timeStr);
        ++row;
    }
    // 自动调整列宽
    xlsx.setColumnWidth(1, 6);   // 序号
    xlsx.setColumnWidth(2, 12);  // 员工ID
    xlsx.setColumnWidth(3, 15);  // 员工姓名
    xlsx.setColumnWidth(4, 18);  // 部门
    xlsx.setColumnWidth(5, 22);  // 打卡时间
    // ----- 2.2 第二个工作表：统计摘要 -----
    xlsx.addSheet("统计摘要");
    // 计算基本统计
    qint64 minId = LLONG_MAX, maxId = LLONG_MIN;
    QSet<QString> names, depts;
    QDate firstDate, lastDate;
    for (const AttendanceInfo &rec : records)
    {
        if (rec.employeeId < minId) minId = rec.employeeId;
        if (rec.employeeId > maxId) maxId = rec.employeeId;
        names.insert(rec.employeeName);
        depts.insert(rec.department);
        QDate d = rec.checkTime.date();
        if (!firstDate.isValid() || d < firstDate) firstDate = d;
        if (!lastDate.isValid() || d > lastDate) lastDate = d;
    }
    int summaryRow = 1;
    auto writeSummaryRow = [&](const QString &label, const QString &value)
    {
        xlsx.write(summaryRow, 1, label);
        xlsx.write(summaryRow, 2, value);
        ++summaryRow;
    };

    // 写入统计信息
    writeSummaryRow("报表生成时间", QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    writeSummaryRow("记录总数", QString::number(records.size()));
    writeSummaryRow("涉及员工人数", QString::number(names.size()));
    writeSummaryRow("涉及部门数", QString::number(depts.size()));
    writeSummaryRow("员工ID范围", QString("%1 ~ %2").arg(minId).arg(maxId));
    if (firstDate.isValid() && lastDate.isValid())
    {
        writeSummaryRow("日期范围", firstDate.toString("yyyy-MM-dd") + " 至 " + lastDate.toString("yyyy-MM-dd"));
    }
    // 设置统计表列宽
    xlsx.setColumnWidth(1, 20);
    xlsx.setColumnWidth(2, 30);
    // 3. 保存文件
    if (!xlsx.saveAs(savePath))
    {
        LOG_ERROR(QString("[AIAnalysisManager]: 保存Excel文件失败: %1").arg(savePath));
        return QString();
    }
    LOG_INFO(QString("[AIAnalysisManager]: 报表生成成功: %1").arg(savePath));
    return savePath;
}

QDateTime AIAnalysisManager::parseDateTime(const QString &str)
{
    if (str.isEmpty()) return QDateTime();
    QDateTime dt = QDateTime::fromString(str, Qt::ISODate);
    if (dt.isValid()) return dt;
    QDate d = QDate::fromString(str, "yyyy-MM-dd");
    if (d.isValid()) return QDateTime(d, QTime(0,0,0));
    return QDateTime();
}

void AIAnalysisManager::trimHistory()
{
    // 保留 system 消息（通常第一条）以及最近的 mMaxHistorySize 条
    if (mConversationHistory.size() <= mMaxHistorySize + 1)
    {
        return;
    }
    int startIndex = 0;
    // 如果第一条是 system，则从第二条开始删除
    if (!mConversationHistory.isEmpty() && mConversationHistory.first()["role"].toString() == "system")
    {
        startIndex = 1;
    }
    int removeCount = mConversationHistory.size() - (mMaxHistorySize + 1);
    for (int i = 0; i < removeCount && startIndex < mConversationHistory.size(); ++i)
    {
        mConversationHistory.removeAt(startIndex);
    }
}

