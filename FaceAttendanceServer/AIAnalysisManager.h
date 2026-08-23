#ifndef AIANALYSISMANAGER_H
#define AIANALYSISMANAGER_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QList>
#include <QDateTime>
#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>
#include <QSqlQuery>
#include <QSqlError>
#include <QRegularExpression>
#include <QDir>
#include <QFileInfo>
#include <QDate>
#include <QSet>
#include <QMap>

#include "SqlConnPool.h"
#include "DatabaseManager.h"
#include "xlsxdocument.h"
#include "xlsxformat.h"

class AIAnalysisManager : public QObject
{
    Q_OBJECT
public:
    explicit AIAnalysisManager(QObject *parent = nullptr);
    void loadSettings();
    void sendQuestion(const QString &question);
    void clearHistory();

signals:
    void aiMessageChunk(const QString &chunk);
    void aiMessageFinished();
    // 向UI发送消息
    void aiMessageReady(const QString &content);
    // 网络错误
    void errorOccurred(const QString &error);

private slots:
    // QNetworkReply有数据到达
    void onReadyRead();
    // HTTP请求结束
    void onReplyFinished(QNetworkReply *reply);

private:
    enum class StreamStage
    {
        None,
        // 第一次请求
        InitialRequest,
        // 分析请求的最终回答
        AnalysisRequest,
        // 报告生成的最终回答
        ReportRequest,
        // 工具发生错误后的恢复请求
        ErrorRequest
    };
    struct ToolCallAccumulator
    {
        QString id;
        QString type;
        QString name;
        QString arguments;
    };

    // HTTP请求
    void sendStreamRequest(const QJsonArray &messages, StreamStage stage, bool includeTools);
    // SSE处理
    void processSSEEvent(const QByteArray &event);
    void processSSEData(const QByteArray &data);
    // stream结束后的统一处理
    void finishCurrentStream();
    // 构建函数定义的 JSON
    QJsonArray buildTools() const;
    // 构建系统提示（包含考勤规则，不包含具体记录）
    QString buildSystemPrompt() const;
    // 处理 AI 返回的工具调用请求
    void processToolCalls();
    void handleToolCalls(const QJsonArray &toolCalls, const QString &originalQuestion);
    // 发送错误处理请求
    void sendErrorToolRequest(const QString &toolCallId, const QString &errorMsg);
    // 发送最终的分析请求
    void sendAnalysisRequest(const QList<AttendanceInfo> &records, const QString &toolCallId);
    // 发送最终的报告生成请求
    void sendReportRequest(const QString &reportPath, const QString &toolCallId);
    // 查询数据库考勤记录
    bool queryAttendanceRecords(const  QJsonObject &params, QList<AttendanceInfo> &records, const QString &toolCallId);
    // 生成报表
    QString generateReportFile(const QList<AttendanceInfo> &records);
    // 日期/时间转成
    QDateTime parseDateTime(const QString &str);
    // 控制对话历史长度，防止内存膨胀
    void trimHistory();

    // 常量定义
    static const QString API_URL;
    static const QString MODEL_NAME;
    static const int DEFAULT_DAYS_BACK;

    QNetworkAccessManager *mNetworkManager;
    QNetworkReply *mCurrentReply = nullptr;
    QList<QJsonObject> mConversationHistory;
    QString mDeepSeekKey = nullptr;
    QString mAttendancRule = nullptr;
    int mMaxHistorySize = 20;
    bool mBusy;
    StreamStage mCurrentStage = StreamStage::None;
    QByteArray mStreamBuffer;
    QString mCurrentAIResponse;
    QMap<int, ToolCallAccumulator> mToolCallAccumulators;
    bool mHasToolCall = false;
    bool mStreamDone = false;
};

#endif // AIANALYSISMANAGER_H
