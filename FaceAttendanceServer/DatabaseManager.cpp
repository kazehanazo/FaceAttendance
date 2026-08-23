#include "DatabaseManager.h"

bool DatabaseManager::initialize(QSqlDatabase &db)
{
    QSqlQuery query(db);
    // 开启事务（确保所有创建操作的原子性）
    if (!db.transaction())
    {
        LOG_ERROR(QString("无法开启事务进行表初始化: " + db.lastError().text()));
        return false;
    }
    // 创建员工表
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS employees (
            id BIGINT PRIMARY KEY GENERATED ALWAYS AS IDENTITY,
            employee_id BIGINT NOT NULL,
            employee_name TEXT,
            gender TEXT,
            department TEXT,
            phone_number TEXT,
            photo_path TEXT,
            updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        );
    )"))
    {
        LOG_ERROR(QString("创建员工信息表失败: " + query.lastError().text()));
        db.rollback();
        return false;
    }
    // 创建员工表索引
    QStringList indexSQLs = {
        "CREATE INDEX IF NOT EXISTS idx_employees_employee_id ON employees(employee_id)",
        "CREATE INDEX IF NOT EXISTS idx_employees_department ON employees(department)",
        "CREATE INDEX IF NOT EXISTS idx_employees_employee_name ON employees(employee_name)",
    };
    for (const QString& sql : indexSQLs)
    {
        if (!query.exec(sql))
        {
            LOG_ERROR(QString("创建员工信息表索引失败: " + query.lastError().text()));
            db.rollback();
            return false;
        }
    }
    // 创建人脸特征表
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS face_features (
            id BIGINT PRIMARY KEY GENERATED ALWAYS AS IDENTITY,
            employee_id BIGINT NOT NULL,
            feature_blob BYTEA NOT NULL,
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        );
    )"))
    {
        LOG_ERROR(QString("创建人脸特征表失败: " + query.lastError().text()));
        db.rollback();
        return false;
    }
    // 人脸特征表索引
    indexSQLs = {
        "CREATE INDEX IF NOT EXISTS idx_face_feature_employee_id ON face_features(employee_id)",
    };
    for (const QString& sql : indexSQLs)
    {
        if (!query.exec(sql)) {
            LOG_ERROR(QString("创建人脸特征表索引失败: " + query.lastError().text()));
            db.rollback();
            return false;
        }
    }
    // 创建考勤记录表
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS attendance (
            id BIGINT PRIMARY KEY GENERATED ALWAYS AS IDENTITY,
            employee_id BIGINT NOT NULL,
            employee_name TEXT,
            department TEXT,
            check_time TIMESTAMP,
            image_path TEXT,
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        )
    )"))
    {
        LOG_ERROR(QString("创建考勤记录表失败: " + query.lastError().text()));
        db.rollback();
        return false;
    }
    // 考勤记录表索引
    indexSQLs = {
        "CREATE INDEX IF NOT EXISTS idx_attendance_employee_id ON attendance(employee_id)",
        "CREATE INDEX IF NOT EXISTS idx_attendance_employee_name ON attendance(employee_name)",
    };
    for (const QString& sql : indexSQLs)
    {
        if (!query.exec(sql))
        {
            LOG_ERROR(QString("创建考勤记录表索引失败: " + query.lastError().text()));
            db.rollback();
            return false;
        }
    }
    // 创建员工删除记录表
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS deleted_employees (
            employee_id BIGINT PRIMARY KEY,
            deleted_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        );
    )"))
    {
        LOG_ERROR(QString("创建员工删除记录表失败: " + query.lastError().text()));
        db.rollback();
        return false;
    }
    // 考勤记录表索引
    indexSQLs = {
        "CREATE INDEX IF NOT EXISTS idx_deleted_employees_employee_id ON deleted_employees(employee_id)",
    };
    for (const QString& sql : indexSQLs)
    {
        if (!query.exec(sql))
        {
            LOG_ERROR(QString("创建员工删除记录表引失败: " + query.lastError().text()));
            db.rollback();
            return false;
        }
    }
    // 创建设备表
    if (!query.exec(R"(
        CREATE TABLE IF NOT EXISTS devices (
            id BIGINT PRIMARY KEY GENERATED ALWAYS AS IDENTITY,
            device_id TEXT NOT NULL UNIQUE,
            device_name TEXT,
            secret_hash TEXT NOT NULL,
            enabled BOOLEAN DEFAULT TRUE,
            created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
            updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
        )
    )"))
    {
        LOG_ERROR(QString("创建设备表失败: " + query.lastError().text()));
        db.rollback();
        return false;
    }

    if (!query.exec("CREATE INDEX IF NOT EXISTS idx_devices_device_id ON devices(device_id)"))
    {
        LOG_ERROR(QString("创建设备表索引失败: " + query.lastError().text()));
        db.rollback();
        return false;
    }

    DeviceInfo defaultDevice;
    defaultDevice.deviceId = "device-001";
    defaultDevice.deviceName = "Default Attendance Terminal";
    defaultDevice.secretHash = hashDeviceSecret("device-secret-001");
    defaultDevice.enabled = true;
    QSqlQuery deviceQuery(db);
    deviceQuery.prepare(R"(
        INSERT INTO devices (device_id, device_name, secret_hash, enabled)
        VALUES (:device_id, :device_name, :secret_hash, :enabled)
        ON CONFLICT (device_id) DO NOTHING
    )");
    deviceQuery.bindValue(":device_id", defaultDevice.deviceId);
    deviceQuery.bindValue(":device_name", defaultDevice.deviceName);
    deviceQuery.bindValue(":secret_hash", defaultDevice.secretHash);
    deviceQuery.bindValue(":enabled", defaultDevice.enabled);
    if (!deviceQuery.exec())
    {
        LOG_ERROR(QString("初始化默认设备失败: " + deviceQuery.lastError().text()));
        db.rollback();
        return false;
    }
    // 全部成功，提交事务
    if (!db.commit())
    {
        db.rollback();
        LOG_ERROR(QString("提交事务失败: " + db.lastError().text()));
        return false;
    }
    LOG_INFO("数据库表结构初始化完成");
    return true;
}


bool DatabaseManager::insertDevice(QSqlDatabase& db, const DeviceInfo& info)
{
    QSqlQuery query(db);
    query.prepare("INSERT INTO devices (device_id, device_name, secret_hash, enabled, updated_at)"
                    " VALUES(:device_id, :device_name, :secret_hash, :enabled, CURRENT_TIMESTAMP)");
    query.bindValue(":device_id", info.deviceId);
    query.bindValue(":device_name", info.deviceName);
    query.bindValue(":secret_hash", info.secretHash);
    query.bindValue(":enabled", info.enabled);

    if (!query.exec())
    {
        LOG_ERROR(QString("插入设备失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::insertEmployee(QSqlDatabase &db, const EmployeeInfo &info)
{
    QSqlQuery query(db);
    query.prepare(R"(
        INSERT INTO employees (employee_id, employee_name, gender, department, phone_number, photo_path, updated_at, created_at)
        VALUES (:employee_id, :name, :gender, :department, :phone_number, :photo_path, :updated_at, :created_at)
    )");
    query.bindValue(":employee_id", info.employeeId);
    query.bindValue(":name", info.name);
    query.bindValue(":gender", info.gender);
    query.bindValue(":department", info.department);
    query.bindValue(":phone_number", info.phoneNumber);
    query.bindValue(":photo_path", info.photoPath);
    query.bindValue(":updated_at", info.updatedAt);
    query.bindValue(":created_at", info.updatedAt);

    if (!query.exec())
    {
        LOG_ERROR(QString("插入员工失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::insertFaceFeature(QSqlDatabase &db, const FaceInfo& face)
{
    QSqlQuery query(db);
    query.prepare("INSERT INTO face_features (employee_id, feature_blob) VALUES (:employee_id, :feature_blob)");
    query.bindValue(":employee_id", face.employeeId);
    query.bindValue(":feature_blob", face.featureBlob);

    if (!query.exec())
    {
        LOG_ERROR(QString("添加人脸特征失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::insertAttendance(QSqlDatabase& db, const AttendanceInfo& info)
{
    QSqlQuery query(db);
    query.prepare("INSERT INTO attendance (employee_id, employee_name, department, check_time, image_path)"
                    "VALUES(:employee_id, :employee_name, :department, :check_time, :image_path)");
    query.bindValue(":employee_id", info.employeeId);
    query.bindValue(":employee_name", info.employeeName);
    query.bindValue(":department", info.department);
    query.bindValue(":check_time", info.checkTime.toString(Qt::ISODate));
    query.bindValue(":image_path", info.imagePath);

    if (!query.exec()) 
    {
        LOG_ERROR(QString("插入考勤记录失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::insertDeletedEmployee(QSqlDatabase &db, const qint64 &employeeId)
{
    QSqlQuery query(db);
    query.prepare("INSERT INTO deleted_employees (employee_id, deleted_at) VALUES (:employee_id, CURRENT_TIMESTAMP)");
    query.bindValue(":employee_id", employeeId);
    if (!query.exec())
    {
        LOG_ERROR(QString("插入员工删除记录失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::deleteEmployeeByEmployeeId(QSqlDatabase &db, const qint64& employeeId)
{
    QSqlQuery query(db);
    query.prepare("DELETE FROM employees WHERE employee_id = :employee_id");
    query.bindValue(":employee_id", employeeId);

    if (!query.exec())
    {
        LOG_ERROR(QString("删除员工失败: " + query.lastError().text() +  " employeeId: " + QString::number(employeeId)));
        return false;
    }
    return true;
}

bool DatabaseManager::deleteFaceFeatureByEmployeeId(QSqlDatabase &db, const qint64 &employeeId)
{
    QSqlQuery query(db);
    query.prepare("DELETE FROM face_features WHERE employee_id = :employee_id");
    query.bindValue(":employee_id", employeeId);

    if (!query.exec())
    {
        LOG_ERROR(QString("删除员工人脸特征失败: " + query.lastError().text() +  " employeeId: " + QString::number(employeeId)));
        return false;
    }
    return true;
}

bool DatabaseManager::updateEmployee(QSqlDatabase &db, const EmployeeInfo &info)
{
    QSqlQuery query(db);
    query.prepare("UPDATE employees SET employee_name = :name, gender = :gender, department = :department, "
                  "phone_number = :phone_number, photo_path = :photo_path, updated_at = :updated_at "
                  "WHERE employee_id = :employee_id");
    query.bindValue(":name", info.name);
    query.bindValue(":gender", info.gender);
    query.bindValue(":department", info.department);
	query.bindValue(":phone_number", info.phoneNumber);
    query.bindValue(":photo_path", info.photoPath);
    query.bindValue(":updated_at", info.updatedAt);
    query.bindValue(":employee_id", info.employeeId);

    if (!query.exec())
    {
        LOG_ERROR(QString("更新员工信息失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::updateFaceFeature(QSqlDatabase &db, const FaceInfo &face)
{
    QSqlQuery query(db);
    query.prepare("UPDATE face_features SET feature_blob = :feature_blob WHERE employee_id = :employee_id");
    query.bindValue(":feature_blob", face.featureBlob);
    query.bindValue(":employee_id", face.employeeId);

    if (!query.exec())
    {
        LOG_ERROR(QString("更新员工人脸特征信息失败: " + query.lastError().text()));
        return false;
    }
    return true;
}

bool DatabaseManager::findEmployeeDepartment(QSqlDatabase &db, QList<QString>& deptList)
{
    QSqlQuery query(db);
    query.prepare("SELECT DISTINCT department FROM employees WHERE department IS NOT NULL ORDER BY department");
    if (!query.exec())
    {
        LOG_ERROR(QString("查询员工部门失败: " + query.lastError().text()));
        return false;
    }
    while (query.next())
    {
        deptList.append(query.value(0).toString());
    }
    return true;
}

bool DatabaseManager::findEmployeeByEmployeeId(QSqlDatabase &db, const qint64& employeeId, EmployeeInfo &outInfo)
{
    QSqlQuery query(db);
    query.prepare("SELECT id, employee_id, employee_name, gender, department, phone_number, photo_path, created_at "
                  "FROM employees WHERE employee_id = :employee_id");
    query.bindValue(":employee_id", employeeId);

    if (!query.exec())
    {
        LOG_ERROR(QString("按员工ID查询员工失败: " + query.lastError().text()));
        return false;
    }

    if (query.next())
    {
        outInfo.id = query.value(0).toLongLong();
        outInfo.employeeId = query.value(1).toLongLong();
        outInfo.name = query.value(2).toString();
        outInfo.gender = query.value(3).toString();
        outInfo.department = query.value(4).toString();
		outInfo.phoneNumber = query.value(5).toString();
        outInfo.photoPath = query.value(6).toString();
        outInfo.createdAt = query.value(7).toDateTime();
        return true;
    }
    return false;
}

bool DatabaseManager::findEmployeeByEmployeeName(QSqlDatabase &db, const QString &name, QList<EmployeeInfo>& outList)
{
    QSqlQuery query(db);
    query.prepare("SELECT id, employee_id, employee_name, gender, department, phone_number, photo_path, created_at "
                  "FROM employees WHERE employee_name = :employee_name");
    query.bindValue(":employee_name", name);

    if (!query.exec())
    {
        LOG_ERROR(QString("按姓名查询员工失败: " + query.lastError().text()));
        return false;
    }

    while (query.next())
    {
        EmployeeInfo outInfo;
        outInfo.id = query.value(0).toLongLong();
        outInfo.employeeId = query.value(1).toLongLong();
        outInfo.name = query.value(2).toString();
        outInfo.gender = query.value(3).toString();
        outInfo.department = query.value(4).toString();
        outInfo.phoneNumber = query.value(5).toString();
        outInfo.photoPath = query.value(6).toString();
        outInfo.createdAt = query.value(7).toDateTime();
        outList.append(outInfo);
    }
    return true;
}

bool DatabaseManager::findEmployeesByDepartment(QSqlDatabase &db, const QString &department, QList<EmployeeInfo> &outList)
{
    outList.clear();
    QSqlQuery query(db);
    query.prepare("SELECT id, employee_id, employee_name, gender, department, phone_number, photo_path, created_at "
                  "FROM employees WHERE department = :department");
    query.bindValue(":department", department);

    if (!query.exec())
    {
        LOG_ERROR(QString("查询员工失败: " + query.lastError().text()));
        return false;
    }

    while (query.next())
    {
        EmployeeInfo outInfo;
        outInfo.id = query.value(0).toLongLong();
        outInfo.employeeId = query.value(1).toLongLong();
        outInfo.name = query.value(2).toString();
        outInfo.gender = query.value(3).toString();
        outInfo.department = query.value(4).toString();
		outInfo.phoneNumber = query.value(5).toString();
        outInfo.photoPath = query.value(6).toString();
        outInfo.createdAt = query.value(7).toDateTime();
        outList.append(outInfo);
    }
    return true;
}

bool DatabaseManager::findAllEmployees(QSqlDatabase &db, QList<EmployeeInfo> &outList)
{
    outList.clear();
    QSqlQuery query(db);
    query.prepare("SELECT id, employee_id, employee_name, gender, department, phone_number, photo_path, created_at "
                  "FROM employees ORDER BY employee_id");

    if (!query.exec())
    {
        LOG_ERROR(QString("查询所有员工失败: " + query.lastError().text()));
        return false;
    }

    while (query.next())
    {
        EmployeeInfo outInfo;
        outInfo.id = query.value(0).toLongLong();
        outInfo.employeeId = query.value(1).toLongLong();
        outInfo.name = query.value(2).toString();
        outInfo.gender = query.value(3).toString();
        outInfo.department = query.value(4).toString();
		outInfo.phoneNumber = query.value(5).toString();
        outInfo.photoPath = query.value(6).toString();
        outInfo.createdAt = query.value(7).toDateTime();
        outList.append(outInfo);
    }
    return true;
}

bool DatabaseManager::findAllForSync(QSqlDatabase& db, QList<EmployeeSyncInfo>& outList)
{
    outList.clear();
    QSqlQuery query(db);

    query.prepare("SELECT e.employee_id, e.employee_name, e.department, f.feature_blob, e.updated_at, e.created_at "
                    "FROM employees e LEFT JOIN face_features f ON e.employee_id = f.employee_id "
                    "ORDER BY e.employee_id");
    if (!query.exec()) 
    {
        LOG_ERROR("同步查询失败: " + query.lastError().text());
        return false;
    }
    while (query.next()) 
    {
		EmployeeSyncInfo info;
        info.employeeId = query.value(0).toLongLong();
        info.name = query.value(1).toString();
        info.department = query.value(2).toString();
        info.featureBlob = query.value(3).toByteArray();
        info.updatedAt = query.value(4).toDateTime();
        info.createdAt = query.value(5).toDateTime();
		outList.append(info);
    }
    return true;
}

bool DatabaseManager::findForSyncAfter(QSqlDatabase& db, const QDateTime& lastSyncTime, QList<EmployeeSyncInfo>& outList)
{
    outList.clear();
    QString sinceStr = lastSyncTime.toUTC().toString("yyyy-MM-dd HH:mm:ss");
    QSqlQuery query(db);
    query.prepare(R"(
        SELECT e.employee_id, e.employee_name, e.department, f.feature_blob, e.updated_at, e.created_at
        FROM employees e
        LEFT JOIN face_features f ON e.employee_id = f.employee_id
        WHERE e.updated_at > :since
        ORDER BY e.employee_id
    )");
    query.bindValue(":since", sinceStr);
    if (!query.exec()) 
    {
        LOG_ERROR("findForSyncAfter 查询失败: " + query.lastError().text());
        return false;
    }
    while (query.next()) 
    {
        EmployeeSyncInfo info;
        info.employeeId = query.value(0).toLongLong();
        info.name = query.value(1).toString();
        info.department = query.value(2).toString();
        info.featureBlob = query.value(3).toByteArray();
		info.updatedAt = query.value(4).toDateTime();
		info.createdAt = query.value(5).toDateTime();
        outList.append(info);
    }
    return true;
}

bool DatabaseManager::findAllFaceFeatures(QSqlDatabase &db, QList<FaceInfo> &outList)
{
    outList.clear();
    QSqlQuery query(db);
    query.prepare("SELECT employee_id, feature_blob FROM face_features");
    if (!query.exec())
    {
        LOG_ERROR(QString("查询所有人脸特征失败: " + query.lastError().text()));
        return false;
    }

    while (query.next())
    {
        FaceInfo info;
        info.employeeId = query.value(0).toLongLong();
        info.featureBlob = query.value(1).toByteArray();
        outList.append(info);
    }
    return true;
}

bool DatabaseManager::findFaceFeaturesByEmployeeId(QSqlDatabase &db, const qint64 &employeeId, FaceInfo &outInfo)
{
    QSqlQuery query(db);

    query.prepare("SELECT employee_id, feature_blob FROM face_features WHERE employee_id = :employee_id");
    query.bindValue(":employee_id", employeeId);

    if (!query.exec())
    {
        LOG_ERROR(QString("按员工ID查询员工人脸特征信息失败: " + query.lastError().text()));
        return false;
    }
    if (query.next())
    {
        outInfo.employeeId = query.value(0).toLongLong();
        outInfo.featureBlob = query.value(1).toByteArray();
        return true;
    }
    return false;
}

bool DatabaseManager::findDeletedEmployeeForSync(QSqlDatabase &db, const QDateTime &lastSyncTime, QList<qint64> &employeeIdList)
{
    employeeIdList.clear();
    QSqlQuery query(db);
    QString sinceStr = lastSyncTime.toUTC().toString("yyyy-MM-dd HH:mm:ss");
    query.prepare("SELECT employee_id FROM deleted_employees WHERE deleted_at > :since");
    query.bindValue(":since", sinceStr);
    if (!query.exec())
    {
        LOG_ERROR("同步查询失败: " + query.lastError().text());
        return false;
    }
    while (query.next())
    {
        employeeIdList.append(query.value(0).toLongLong());
    }
    return true;
}

bool DatabaseManager::findAttendanceRecords(QSqlDatabase &db, const queryRange &range, QList<AttendanceInfo> &outList)
{
    QMap<QString, QVariant> bindParams;
    QString sql = "SELECT employee_id, employee_name, department, check_time FROM attendance WHERE 1=1";
    if (!range.keyword.isEmpty())
    {
        sql += " AND (CAST(employee_id AS TEXT) LIKE :keyword OR employee_name LIKE :keyword)";
        bindParams[":keyword"] = "%" + range.keyword + "%";
    }
    if (!range.dept.isEmpty())
    {
        sql += " AND department = :dept";
        bindParams[":dept"] = range.dept;
    }
    if (!range.start.isNull())
    {
        sql += " AND check_time >= :start";
        bindParams[":start"] = range.start.toString("yyyy-MM-dd hh:mm:ss");
    }
    if (!range.end.isNull())
    {
        QDateTime endPlus = range.end.addDays(1);
        sql += " AND check_time < :end";
        bindParams[":end"] = endPlus.toString("yyyy-MM-dd hh:mm:ss");
    }
    sql += " ORDER BY check_time DESC";
    QSqlQuery query(db);
    query.prepare(sql);
    for (auto it = bindParams.begin(); it != bindParams.end(); ++it)
    {
        query.bindValue(it.key(), it.value());
    }
    if (!query.exec())
    {
        LOG_ERROR("考勤查询失败: " + query.lastError().text());
        return false;
    }
    while (query.next())
    {
        AttendanceInfo info;
        info.employeeId = query.value(0).toLongLong();
        info.employeeName = query.value(1).toString();
        info.department = query.value(2).toString();
        info.checkTime = query.value(3).toDateTime();
        outList.append(info);
    }
    return true;
}

bool DatabaseManager::createEmployeeId(QSqlDatabase &db, qint64& employeeId)
{
    int year = QDate::currentDate().year();
    QString seqName = QString("employee_seq_%1").arg(year);
    QSqlQuery query(db);
    // 如果不存在，则创建Sequence
    if (!query.exec(QString("CREATE SEQUENCE IF NOT EXISTS %1 START 1 INCREMENT 1").arg(seqName)))
    {
		LOG_ERROR("创建Sequence失败: " + query.lastError().text());
        return false;
    }
    // 获取下一个序号
    if (!query.exec(QString("SELECT nextval('%1')").arg(seqName)))
    {
		LOG_ERROR("获取下一个序号失败: " + query.lastError().text());
        return false;
    }
    if (!query.next()) return false;
    qint64 seq = query.value(0).toLongLong();
    if (seq > 9999)
    {
        LOG_ERROR("本年度工号已用完");
        return false;
    }
    employeeId = year * 10000LL + seq;
    return true;
}

QString DatabaseManager::hashDeviceSecret(const QString& deviceSecret)
{
    return QString::fromLatin1(QCryptographicHash::hash(deviceSecret.toUtf8(), QCryptographicHash::Sha256).toHex());
}

bool DatabaseManager::authenticateDevice(QSqlDatabase& db, const QString& deviceId, const QString& deviceSecret, DeviceInfo& outInfo)
{
    QSqlQuery query(db);
    query.prepare("SELECT id, device_id, device_name, secret_hash, enabled, created_at, updated_at "
                  "FROM devices WHERE device_id = :device_id");
    query.bindValue(":device_id", deviceId);
    if (!query.exec())
    {
        LOG_ERROR(QString("查询设备失败 (deviceId=%1): %2").arg(deviceId, query.lastError().text()));
        return false;
    }
    if (!query.next())
    {
        LOG_INFO(QString("设备不存在: %1").arg(deviceId));
        return false;
    }
    outInfo.id = query.value(0).toLongLong();
    outInfo.deviceId = query.value(1).toString();
    outInfo.deviceName = query.value(2).toString();
    outInfo.secretHash = query.value(3).toString();
    outInfo.enabled = query.value(4).toBool();
    outInfo.createdAt = query.value(5).toDateTime();
    outInfo.updatedAt = query.value(6).toDateTime();
    if (!outInfo.enabled)
    {
        LOG_INFO(QString("设备已被禁用: %1").arg(deviceId));
        return false;
    }
    if (outInfo.secretHash != hashDeviceSecret(deviceSecret))
    {
        LOG_INFO(QString("设备密钥错误: %1").arg(deviceId));
        return false;
    }
    return true;
}

