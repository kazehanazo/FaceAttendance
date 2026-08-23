#include "MainWindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QMessageBox>
#include "Log.h"
#include "SqlConnPool.h"
#include "DatabaseManager.h"
#include "HttpServer.h"
#include "WebSocketServer.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("FaceAttendanceServer");
    Log::instance(); // 单例日志系统初始化
    SqlConnPool::instance().init(); // 数据库连接池初始化
    // 初始化数据库相关表
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if(!dbManager.initialize(db))
    {
        QString msg = "数据库表结构初始化失败，请联系管理员。\n请检查日志文件获取详细信息。";
        LOG_ERROR(msg);
        QMessageBox::critical(nullptr, "系统初始化失败", msg);
        return -1;
    }
    // 启动HTTP服务器,监听端口8080
    HttpServer httpServer;
    if (httpServer.listen(QHostAddress::Any, 8080))
    {
        LOG_INFO("HTTP服务器正在监听端口：8080");
    }
    else
    {
        QString msg = "HTTP服务器启动失败。\n请检查日志文件获取详细信息。";
        LOG_ERROR(msg);
        QMessageBox::critical(nullptr, "系统初始化失败", msg);
    }
    // 启动WebSocket服务器,监听端口8081
    if(WebSocketServer::instance().init(8081))
    {
        LOG_INFO("WebSocket服务器正在监听端口：8081");
    }
    else
    {
        QString msg = "WebSocket服务器启动失败。\n请检查日志文件获取详细信息。";
        LOG_ERROR(msg);
        QMessageBox::critical(nullptr, "系统初始化失败", msg);
    }
    MainWindow w;
    w.show();
    return QApplication::exec();
}
