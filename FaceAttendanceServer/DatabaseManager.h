#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#pragma once

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QDebug>
#include <QString>
#include <QList>
#include <QByteArray>
#include <QDateTime>
#include <QCryptographicHash>

#include "Log.h"

// 员工信息结构体
struct EmployeeInfo 
{
    qint64 id = 0;
    qint64 employeeId = 0;
    QString name;
    QString gender;
    QString department;
	QString phoneNumber;
    QString photoPath;
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct EmployeeSyncInfo 
{
    qint64 employeeId = 0;
    QString name;
    QString department;
    QByteArray featureBlob;
    QDateTime createdAt;
    QDateTime updatedAt;
};

struct FaceInfo
{
    qint64 employeeId = 0;
    QByteArray featureBlob;
};

struct DeviceInfo
{
    qint64 id = 0;
    QString deviceId;
    QString deviceName;
    QString secretHash;
    bool enabled = true;
    QDateTime createdAt;
    QDateTime updatedAt;
};
struct AttendanceInfo 
{
    qint64 employeeId;
    QString employeeName;
    QString department;
    QDateTime checkTime;
    QString imagePath;   // 服务器本地图片路径
};

struct queryRange
{
    QString keyword;
    QString dept;
    QDateTime start;
    QDateTime end;
};

class DatabaseManager
{
public:
    bool initialize(QSqlDatabase &db);

    bool insertEmployee(QSqlDatabase &db, const EmployeeInfo& info);
    bool insertFaceFeature(QSqlDatabase &db, const FaceInfo& face);
    bool insertDevice(QSqlDatabase &db, const DeviceInfo& info);
    bool insertAttendance(QSqlDatabase& db, const AttendanceInfo& info);
    bool insertDeletedEmployee(QSqlDatabase& db, const qint64& employeeId);

    bool deleteEmployeeByEmployeeId(QSqlDatabase &db, const qint64& employeeId);
    bool deleteFaceFeatureByEmployeeId(QSqlDatabase &db, const qint64& employeeId);

    bool updateEmployee(QSqlDatabase &db, const EmployeeInfo& info);
    bool updateFaceFeature(QSqlDatabase &db, const FaceInfo& face);

    bool findEmployeeDepartment(QSqlDatabase &db, QList<QString>& deptList);
    bool findEmployeeByEmployeeId(QSqlDatabase &db, const qint64& employeeId, EmployeeInfo& outInfo);
    bool findEmployeeByEmployeeName(QSqlDatabase &db, const QString& name, QList<EmployeeInfo>& outList);
    bool findEmployeesByDepartment(QSqlDatabase &db, const QString& department, QList<EmployeeInfo>& outList);
    bool findAllEmployees(QSqlDatabase &db, QList<EmployeeInfo>& outList);
    bool findAllForSync(QSqlDatabase& db, QList<EmployeeSyncInfo>& outList);
    bool findForSyncAfter(QSqlDatabase& db, const QDateTime& lastSyncTime, QList<EmployeeSyncInfo>& outList);
    bool findAllFaceFeatures(QSqlDatabase &db, QList<FaceInfo>& outList);
    bool findFaceFeaturesByEmployeeId(QSqlDatabase &db, const qint64& employeeId, FaceInfo& outInfo);
    bool findDeletedEmployeeForSync(QSqlDatabase &db, const QDateTime& lastSyncTime, QList<qint64>& employeeIdList);
    bool findAttendanceRecords(QSqlDatabase &db,const queryRange& range, QList<AttendanceInfo> &outList);

    bool createEmployeeId(QSqlDatabase &db, qint64& employeeId);
    QString hashDeviceSecret(const QString& deviceSecret);
    bool authenticateDevice(QSqlDatabase& db, const QString& deviceId, const QString& deviceSecret, DeviceInfo& outInfo);
};
#endif // EMPLOYEEDAO_H
