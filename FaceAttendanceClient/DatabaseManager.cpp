#include "DatabaseManager.h"

DatabaseManager::DatabaseManager(QObject* parent): QObject(parent)
{
    connectionName = QString("attendance_client_%1").arg(reinterpret_cast<quintptr>(this));
}

DatabaseManager::~DatabaseManager()
{
    if (db.isOpen())
    {
        db.close();
    }
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);
}

bool DatabaseManager::open(const QString& dbPath)
{
    db = QSqlDatabase::addDatabase("QSQLITE", connectionName);
    db.setDatabaseName(dbPath);
    if (!db.open())
    {
        qWarning() << "Open database failed:" << db.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::initTables()
{
    QSqlQuery query(db);
    // 开启事务（确保所有创建操作的原子性）
    if (!db.transaction())
    {
        qWarning() << "无法开启事务进行表初始化: " << db.lastError().text();
        return false;
    }
    // 初始化员工缓存表
    if(!query.exec(R"(
        CREATE TABLE IF NOT EXISTS employee_cache (
            employee_id BIGINT NOT NULL PRIMARY KEY,
            employee_name TEXT NOT NULL,
            department TEXT,
            feature_blob BLOB NOT NULL,
            updated_at TEXT NOT NULL,
            created_at TEXT NOT NULL
        )
    )"))
    {
        qWarning() << "创建员工信息表失败: " << query.lastError().text();
        db.rollback();
        return false;
    }
    // 创建员工表索引
    if (!query.exec("CREATE INDEX IF NOT EXISTS idx_employees_employee_id ON employee_cache(employee_id)"))
    {
        qWarning() << "创建员工信息表索引失败: " << query.lastError().text();
        db.rollback();
        return false;
    }
    // 初始化同步队列表
    if(!query.exec(R"(
        CREATE TABLE IF NOT EXISTS sync_queue (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            payload TEXT NOT NULL,
            image_path TEXT,
            created_at TEXT NOT NULL
        )
    )"))
    {
        qWarning() << "创建同步队列表失败: " << query.lastError().text();
        db.rollback();
        return false;
    }
    // 全部成功，提交事务
    if (!db.commit())
    {
        db.rollback();
        qWarning() << "提交事务失败: " << db.lastError().text();
        return false;
    }
    qDebug() << "数据库表结构初始化完成";
    return true;
}

bool DatabaseManager::insertEmployee(const employeeInfo& info)
{
    QSqlQuery query(db);
    query.prepare(R"(INSERT OR REPLACE INTO employee_cache
        (employee_id, employee_name, department, feature_blob, updated_at, created_at)
        VALUES (:id, :name, :dept, :feature, :updated, :created)
    )");
    query.bindValue(":id", info.employeeId);
    query.bindValue(":name", info.employeeName);
    query.bindValue(":dept", info.department);
    query.bindValue(":feature", info.feature);
    query.bindValue(":updated", info.updatedAt);
    query.bindValue(":created", info.createdAt);
    if (!query.exec())
    {
        qWarning() << "插入员工信息失败: " << query.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::insertAttendance(const qint64& employeeId, const QString& employeeName, const QString& department, const QString& imagePath)
{
    QJsonObject obj;
    obj["employeeId"] = employeeId;
    obj["employeeName"] = employeeName;
    obj["department"] = department;
    obj["checkTime"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    QJsonDocument doc(obj);
    QString payload = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
    QSqlQuery query(db);
    query.prepare(R"(
        INSERT INTO sync_queue (payload, image_path, created_at)
        VALUES (:payload, :image, :time)
    )");
    query.bindValue(":payload", payload);
    query.bindValue(":image", imagePath);
    query.bindValue(":time", QDateTime::currentDateTime().toString(Qt::ISODate));
    if (!query.exec())
    {
        qWarning() << "插入同步考勤记录失败: " << query.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::batchUpdateEmployees(const QList<employeeInfo> &employees)
{
    if (employees.isEmpty()) return true;
    if (!db.transaction())
    {
        qWarning() << "无法开启事务批量更新员工";
        return false;
    }
    QSqlQuery query(db);
    query.prepare(R"(INSERT OR REPLACE INTO employee_cache
        (employee_id, employee_name, department, feature_blob, updated_at, created_at)
        VALUES (:id, :name, :dept, :feature, :updated, :created)
    )");
    for (const auto& emp : employees)
    {
        query.bindValue(":id", emp.employeeId);
        query.bindValue(":name", emp.employeeName);
        query.bindValue(":dept", emp.department);
        query.bindValue(":feature", emp.feature);
        query.bindValue(":updated", emp.updatedAt);
        query.bindValue(":created", emp.createdAt);
        if (!query.exec())
        {
            db.rollback();
            qWarning() << "批量插入员工失败:" << query.lastError().text();
            return false;
        }
    }
    if (!db.commit())
    {
        db.rollback();
        qWarning() << "批量提交事务失败";
        return false;
    }
    return true;
}

bool DatabaseManager::deleteEmployee(qint64 employeeId)
{
    QSqlQuery query(db);
    query.prepare("DELETE FROM employee_cache WHERE employee_id = ?");
    query.addBindValue(employeeId);
    if (!query.exec())
    {
        qWarning() << "删除员工失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::batchDeleteEmployees(const QList<qint64> &employeeIds)
{
    if (employeeIds.isEmpty()) return true;
    if (!db.transaction())
    {
        qWarning() << "无法开启事务批量删除员工";
        return false;
    }
    QSqlQuery query(db);
    query.prepare("DELETE FROM employee_cache WHERE employee_id = :id");
    for (qint64 id : employeeIds)
    {
        query.bindValue(":id", id);
        if (!query.exec())
        {
            db.rollback();
            qWarning() << "批量删除员工失败，ID:" << id << "错误:" << query.lastError().text();
            return false;
        }
    }
    if (!db.commit())
    {
        db.rollback();
        qWarning() << "批量删除事务提交失败";
        return false;
    }
    return true;
}

QList<employeeInfo> DatabaseManager::findAllemployeeInfo()
{
    QList<employeeInfo> infos;
    QSqlQuery query(db);
    query.prepare("SELECT employee_id, employee_name, department, feature_blob FROM employee_cache ORDER BY employee_id");
    if (!query.exec())
    {
        qWarning() << "查询所有员工信息失败:" << query.lastError().text();
        return infos;
    }
    while (query.next())
    {
        employeeInfo info;
        info.employeeId = query.value(0).toLongLong();
        info.employeeName = query.value(1).toString();
        info.department = query.value(2).toString();
        info.feature = query.value(3).toByteArray();
        infos.append(info);
    }
    return infos;
}

QList<QVariantMap> DatabaseManager::findPendingSyncRecords(int limit)
{
    QList<QVariantMap> list;
    QSqlQuery query(db);
    query.prepare("SELECT id, payload, image_path FROM sync_queue ORDER BY created_at ASC LIMIT ?");
    query.addBindValue(limit);
    if (!query.exec())
    {
        qWarning() << "获取待同步的考勤记录失败: " << query.lastError().text();
        return list;
    }
    while (query.next())
    {
        QVariantMap m;
        m["sync_id"] = query.value(0).toLongLong();
        m["payload"]  = query.value(1).toString();
        m["image_path"] = query.value(2).toString();
        list.append(m);
    }
    return list;
}

bool DatabaseManager::removeSyncQueue(qint64 syncId)
{
    QSqlQuery query(db);
    query.prepare("DELETE FROM sync_queue WHERE id = ?");
    query.addBindValue(syncId);
    if (!query.exec())
    {
        qWarning() << "removeSyncQueue failed:" << query.lastError().text();
        return false;
    }
    return true;
}
