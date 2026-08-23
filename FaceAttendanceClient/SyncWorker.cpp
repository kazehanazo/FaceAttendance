#include "SyncWorker.h"

SyncWorker::SyncWorker(QObject* parent): QObject(parent)
{
    syncTimer = new QTimer(this);
    syncTimer->setInterval(30 * 60 * 1000); // 默认30分钟
    connect(syncTimer, &QTimer::timeout, this, &SyncWorker::onSyncTimer);

    uploadTimer = new QTimer(this);
    uploadTimer->setInterval(5000); // 默认5秒
    connect(uploadTimer, &QTimer::timeout, this, &SyncWorker::onUploadTimer);
}

void SyncWorker::start()
{
    syncTimer->start();
    uploadTimer->start();
    // 立即执行一次
    onUploadTimer();
    onSyncTimer();
}

void SyncWorker::stop()
{
    syncTimer->stop();
    uploadTimer->stop();
}

void SyncWorker::setOnline(bool online)
{
    serverOnline = online;
}

void SyncWorker::setSyncInterval(int ms)
{
    syncTimer->setInterval(std::max(30 * 60 * 1000, ms));
}

void SyncWorker::setUploadInterval(int ms)
{
    uploadTimer->setInterval(std::max(1000, ms));
}

void SyncWorker::onSyncTimer()
{
    if (serverOnline) emit syncRequested();
}

void SyncWorker::onUploadTimer()
{
    if (serverOnline) emit uploadRequested();
}
