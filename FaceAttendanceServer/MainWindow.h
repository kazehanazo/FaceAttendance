#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#pragma once

#include <QMainWindow>
#include <QListWidget>
#include <QLabel>
#include <QSql>
#include <QSqlQuery>
#include <QSqlQueryModel>
#include <QSqlError>
#include <QDateTime>
#include <QMessageBox>
#include <QDebug>
#include <QTextEdit>
#include <QTimer>
#include <QQueue>
#include <QScrollBar>
#include <QTextCursor>
#include <QTextBlock>

#include "DatabaseManager.h"
#include "EmployeeRegister.h"
#include "WebSocketServer.h"
#include "AIAnalysisManager.h"
#include "ChatBubbleWidget.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

signals:
    void employeeDeleted(qint64 employeeId);

private slots:
    void appendLogMessage(int level, const QString& msg);
    void appendAIMessage(const QString &content);
    void onAIMessageFinished();
    void onAIError( const QString &error);
    void onAddEmployeePushButtonClicked();
    void onQueryEmployeePushButtonClicked();
    void onUpdateEmployeePushButtonClicked();
    void onDeleteEmployeePushButtonClicked();
    void onQueryAttendancePushButtonClicked();
    void onAiAnalysisPushButtonClicked();
    void onReturnHomePushButtonClicked();
    void onSearchEmpPushButtonClicked();
    void onSearchATTPushButtonClicked();
    void onSendAnalysisPushButtonClicked();

private:
    void showWaitingMessage();
    void removeWaitingMessage();

    Ui::MainWindow *ui;
    QSqlQueryModel *mEmpModel;           // 用于显示考勤列表
    QSqlQueryModel *mATTModel;           // 用于显示考勤列表
    AIAnalysisManager *mAiManager;
    QListWidgetItem *mCurrentAIItem = nullptr;
    ChatBubbleWidget *mCurrentAIBubble = nullptr;
    QListWidgetItem *mWaitMsgItem = nullptr;
    QWidget *mWaitMsgWidget = nullptr;
    QLabel *mWaitMsgLabel = nullptr;
};
#endif // MAINWINDOW_H
