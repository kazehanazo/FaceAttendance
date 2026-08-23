#ifndef SYNCWORKER_H
#define SYNCWORKER_H

#include <QObject>
#include <QTimer>
#include <algorithm>

class SyncWorker : public QObject
{
    Q_OBJECT

public:
    explicit SyncWorker(QObject* parent = nullptr);



public slots:
    void start();
    void stop();
    void setOnline(bool online);
    void setSyncInterval(int ms);
    void setUploadInterval(int ms);

signals:
    void syncRequested();           // 触发员工同步
    void uploadRequested();         // 触发考勤上传

private slots:

    void onSyncTimer();
    void onUploadTimer();

private:
    QTimer *syncTimer;
    QTimer *uploadTimer;
    bool serverOnline = false;
};

#endif // SYNCWORKER_H
