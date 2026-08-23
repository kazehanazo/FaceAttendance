#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QDateTime>
#include <QDebug>
#include <QMetaType>
#include <QVariant>
#include <QVector>
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

struct employeeInfo // 用户信息
{
    qint64 employeeId;
    QString employeeName;
    QString department;
    QByteArray feature;
    QString updatedAt;
    QString createdAt;
};

Q_DECLARE_METATYPE(employeeInfo)

class DatabaseManager : public QObject
{
    Q_OBJECT

public:
    explicit DatabaseManager(QObject* parent = nullptr);
    ~DatabaseManager() override;

    bool open(const QString& dbPath);
    bool initTables();

    bool insertEmployee(const employeeInfo& info);
    bool insertAttendance(const qint64& employeeId, const QString& employeeName, const QString& department, const QString& imagePath);
    bool batchUpdateEmployees(const QList<employeeInfo>& employeess); // syncTime 作为本次同步的时间戳
    bool deleteEmployee(qint64 employeeId);
    bool batchDeleteEmployees(const QList<qint64>& employeeIds);
    QList<employeeInfo> findAllemployeeInfo();
    QList<QVariantMap> findPendingSyncRecords(int limit = 50);
    bool removeSyncQueue(qint64 syncId);

private:
    bool execSql(const QString& sql);

    QSqlDatabase db;
    QString connectionName;

};
#endif // SQLITEMANAGER_H
