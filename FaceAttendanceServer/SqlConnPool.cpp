#include "SqlConnPool.h"

SqlConnPool& SqlConnPool::instance()
{
    static SqlConnPool pool;
    return pool;
}

void SqlConnPool::init()
{
    QMutexLocker locker(&mutex);
    if (isInitialized) return;
    // 从环境变量获取连接信息或使用默认值
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    mHost = env.value("FACE_PG_HOST", "127.0.0.1");
    mPort = env.value("FACE_PG_PORT", "5432").toInt();
    mDbname = env.value("FACE_PG_DB", "attendance_server");
    mUser = env.value("FACE_PG_USER", "postgres");
    mPassword = env.value("FACE_PG_PASS", "postgres");
	isInitialized = true;
}

QSqlDatabase SqlConnPool::getConn()
{
    if (!isInitialized) 
    {
		LOG_ERROR("数据库连接池未初始化，请先调用 init() 方法。");
        return QSqlDatabase(); // 返回无效连接
    }
	// 第一次调用时，创建新的连接并存入线程局部存储
    if (!threadConn.hasLocalData())
    {
        QString connName = QString("Conn_%1").arg(reinterpret_cast<quintptr>(QThread::currentThreadId()));
        QSqlDatabase db = QSqlDatabase::addDatabase("QPSQL", connName);
        db.setHostName(mHost);
        db.setPort(mPort);
        db.setDatabaseName(mDbname);
        db.setUserName(mUser);
        db.setPassword(mPassword);
        if (!db.open())
        {
            LOG_ERROR(QString("无法打开数据库连接: %1").arg(db.lastError().text()));
			return QSqlDatabase(); // 返回无效连接
        }
        // 存入线程局部存储
        threadConn.setLocalData(db);
    }
    QSqlDatabase db = threadConn.localData();
    if (!db.isOpen())
    {
        // 尝试重新打开
        db.open();
        if (!db.isOpen())
        {
            LOG_ERROR("重新打开数据库连接失败");
            return QSqlDatabase(); // 返回无效连接
        }
    }
    return db;
}

