#ifndef THREADPOOL_H
#define THREADPOOL_H

#pragma once
#include <QThread>
#include <QVector>
#include <QQueue>
#include <QMutex>
#include <QWaitCondition>
#include <functional>

class ThreadPool
{
public:
    static ThreadPool& Instance();
    bool addTask(std::function<void()> task);
    void setMaxQueueSize(int maxSize);
    ~ThreadPool();
private:
    explicit ThreadPool(size_t threadCount = 8, int maxQueueSize = 1024);
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;

    QVector<QThread*> workers;
    QQueue<std::function<void()>> tasks;
    QMutex mutex;
    QWaitCondition cond;
    bool isClosed;
    int mMaxQueueSize;
};

#endif // THREADPOOL_H
