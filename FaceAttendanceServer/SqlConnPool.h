#ifndef SQLCONNPOOL_H
#define SQLCONNPOOL_H

#pragma once
#include <QSqlDatabase>
#include <QThread>
#include <QThreadStorage>
#include <QWaitCondition>
#include <QSqlQuery>
#include <QSqlError>
#include <QCryptographicHash>
#include <QMutex>
#include <QQueue>
#include <QString>
#include <QMap>
#include <QDebug>
#include <QCoreApplication>
#include <QProcessEnvironment>

#include "Log.h"

class SqlConnPool
{
public:
    static SqlConnPool& instance();
    void init();
    QSqlDatabase getConn();

private:
    SqlConnPool() = default;
    ~SqlConnPool() = default;
    Q_DISABLE_COPY(SqlConnPool)

    QString mHost;
    int mPort = 5432;
    QString mDbname;
    QString mUser;
    QString mPassword;
    QThreadStorage<QSqlDatabase> threadConn;
    bool isInitialized = false;
    QMutex mutex;
};

#endif // SQLCONNPOOL_H
