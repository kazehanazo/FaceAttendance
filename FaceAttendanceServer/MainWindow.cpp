#include "MainWindow.h"
#include "./ui_MainWindow.h"

MainWindow::MainWindow(QWidget *parent): QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    mEmpModel = new QSqlQueryModel(this);
    mATTModel = new QSqlQueryModel(this);
    ui->stackedWidget->setCurrentWidget(ui->homePage);

    ui->employeeRecordTableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive); // 允许用户拖动列宽
    ui->employeeRecordTableView->setEditTriggers(QAbstractItemView::NoEditTriggers); // 只读模式
    ui->employeeRecordTableView->setSelectionBehavior(QAbstractItemView::SelectRows); // 整行选中
    ui->employeeRecordTableView->setSelectionMode(QAbstractItemView::SingleSelection); // 单行选择

    ui->attendanceTableView->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    ui->attendanceTableView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->attendanceTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->attendanceTableView->setSelectionMode(QAbstractItemView::SingleSelection);

    connect(ui->addEmployeePushButton, &QPushButton::clicked, this, &MainWindow::onAddEmployeePushButtonClicked);
    connect(ui->queryEmployeePushButton, &QPushButton::clicked, this, &MainWindow::onQueryEmployeePushButtonClicked);
    connect(ui->updateEmployeePushButton, &QPushButton::clicked, this, &MainWindow::onUpdateEmployeePushButtonClicked);
    connect(ui->deleteEmployeePushButton, &QPushButton::clicked, this, &MainWindow::onDeleteEmployeePushButtonClicked);
    connect(ui->queryAttendancePushButton, &QPushButton::clicked, this, &MainWindow::onQueryAttendancePushButtonClicked);
    connect(ui->aiAnalysisPushButton, &QPushButton::clicked, this, &MainWindow::onAiAnalysisPushButtonClicked);
    connect(ui->returnHomePushButton, &QPushButton::clicked, this, &MainWindow::onReturnHomePushButtonClicked);
    connect(ui->searchEmpPushButton, &QPushButton::clicked, this, &MainWindow::onSearchEmpPushButtonClicked);
    connect(ui->searchATTPushButton, &QPushButton::clicked, this, &MainWindow::onSearchATTPushButtonClicked);
    connect(ui->sendAnalysisPushButton, &QPushButton::clicked, this, &MainWindow::onSendAnalysisPushButtonClicked);
    connect(&Log::instance(), &Log::logMessage, this, &MainWindow::appendLogMessage);
    connect(this, &MainWindow::employeeDeleted, &WebSocketServer::instance(), &WebSocketServer::onEmployeeDeleted);
    mAiManager = new AIAnalysisManager(this);
    connect(mAiManager, &AIAnalysisManager::aiMessageChunk, this, &MainWindow::appendAIMessage);
    connect(mAiManager, &AIAnalysisManager::aiMessageFinished, this, &MainWindow::onAIMessageFinished);
    connect(mAiManager, &AIAnalysisManager::errorOccurred, this, &MainWindow::onAIError);
    mAiManager->loadSettings();
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::appendLogMessage(int level, const QString &msg)
{
    qDebug() << msg;
    QListWidgetItem* item = new QListWidgetItem(msg.trimmed());

    // 根据级别枚举设置颜色（Log::getLevel 返回 "DEBUG", "INFO" 等，也可直接判断 level）
    switch (level) {
    case 0:  // DEBUG
        item->setForeground(Qt::gray);
        break;
    case 1:  // INFO
        item->setForeground(Qt::darkGreen);
        break;
    case 2:  // WARN
        item->setForeground(QColor(255, 165, 0)); // 橙色
        break;
    case 3:  // ERROR
        item->setForeground(Qt::red);
        item->setBackground(QColor(255, 200, 200));
        break;
    default:
        item->setForeground(Qt::black);
    }

    ui->logInfoListWidget->addItem(item);
    ui->logInfoListWidget->scrollToBottom();

    while (ui->logInfoListWidget->count() > 500)
    {
        delete ui->logInfoListWidget->takeItem(0);
    }
}

void MainWindow::appendAIMessage(const QString &content)
{
    if (content.isEmpty()) return;
    if (!mCurrentAIBubble)
    {
        // 删除等待消息
        removeWaitingMessage();
        // 创建一个空AI气泡
        mCurrentAIBubble = new ChatBubbleWidget(ChatBubbleWidget::MessageType::AI);
        mCurrentAIItem = new QListWidgetItem();
        ui->msgListWidget->addItem(mCurrentAIItem);
        ui->msgListWidget->setItemWidget(mCurrentAIItem,mCurrentAIBubble);
        mCurrentAIBubble->setText(content);
    }
    else mCurrentAIBubble->appendText(content);
    // 更新 QListWidgetItem 高度
    if (mCurrentAIItem && mCurrentAIBubble)
    {
        QSize bubbleSize = mCurrentAIBubble->sizeHint();
        mCurrentAIItem->setSizeHint(bubbleSize);
        // 强制 QListWidget 重新布局
        ui->msgListWidget->doItemsLayout();
    }
    ui->msgListWidget->scrollToBottom();
}

void MainWindow::onAIMessageFinished()
{
    LOG_INFO("AI消息输出完成");
    // 当前AI消息结束
    mCurrentAIItem = nullptr;
    mCurrentAIBubble = nullptr;
    ui->msgListWidget->scrollToBottom();
    ui->sendAnalysisPushButton->setEnabled(true);
}

void MainWindow::onAIError(const QString &error)
{
    // 删除等待提示
    removeWaitingMessage();
    // 如果AI气泡已经创建
    if (mCurrentAIBubble)
    {
        mCurrentAIBubble->setText("❌ AI请求失败：" + error);
        mCurrentAIItem->setSizeHint(mCurrentAIBubble->sizeHint());
    }
    else
    {
        // 没有AI气泡就创建一个
        QListWidgetItem *item = new QListWidgetItem();
        ChatBubbleWidget *bubble = new ChatBubbleWidget(ChatBubbleWidget::MessageType::AI);
        bubble->setText("❌ AI请求失败：" + error);
        ui->msgListWidget->addItem(item);
        ui->msgListWidget->setItemWidget(item, bubble);
        item->setSizeHint(bubble->sizeHint());
    }
    mCurrentAIItem = nullptr;
    mCurrentAIBubble = nullptr;
    ui->msgListWidget->scrollToBottom();
    ui->sendAnalysisPushButton->setEnabled(true);
}

void MainWindow::onAddEmployeePushButtonClicked()
{
    ui->employeeRegisterWidget->setEditMode(-1);
    ui->stackedWidget->setCurrentWidget(ui->employeeInfoPage);
}

void MainWindow::onQueryEmployeePushButtonClicked()
{
    ui->searchEmpLineEdit->clear();
    ui->searchEmpStartDateTimeEdit->setDateTime(QDateTime::currentDateTime().addDays(-30));
    ui->searchEmpEndDateTimeEdit->setDateTime(QDateTime::currentDateTime());
    ui->searchEmpComboBox->clear();
    ui->searchEmpComboBox->addItem("全部部门", "");
    mEmpModel->clear();
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isOpen())
    {
        LOG_ERROR("数据库连接失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库连接失败，请检查配置");
        return;
    }
    QList<QString> deptList;
    if(!dbManager.findEmployeeDepartment(db, deptList))
    {
        QMessageBox::warning(this, "错误", "数据库查询错误，无法加载部门列表");
        LOG_ERROR("考勤记录页面: 查询数据库员工部门列表失败");
    }
    else
    {
        for(auto dept: deptList)
        {
            if (!dept.isEmpty()) ui->searchEmpComboBox->addItem(dept, dept);
        }
    }
    ui->stackedWidget->setCurrentWidget(ui->employeeRecordPage);
}

void MainWindow::onUpdateEmployeePushButtonClicked()
{
    if (!mEmpModel || mEmpModel->rowCount() == 0)
    {
        QMessageBox::information(this, "提示", "请先查询员工信息并选择一条记录");
        return;
    }
    // 获取选中的员工ID
    QModelIndexList selected = ui->employeeRecordTableView->selectionModel()->selectedRows();
    if (selected.isEmpty())
    {
        QMessageBox::information(this, "提示", "请先选择一条员工记录");
        return;
    }
    qint64 employeeId = mEmpModel->data(mEmpModel->index(selected.first().row(), 0)).toLongLong();
    ui->employeeRegisterWidget->setEditMode(employeeId);
    ui->stackedWidget->setCurrentWidget(ui->employeeInfoPage);
}

void MainWindow::onDeleteEmployeePushButtonClicked()
{
    if (!mEmpModel || mEmpModel->rowCount() == 0)
    {
        QMessageBox::information(this, "提示", "请先查询员工信息并选择一条记录");
        return;
    }
    QModelIndexList selected = ui->employeeRecordTableView->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        QMessageBox::information(this, "提示", "请先选择一条员工记录");
        return;
    }
    qint64 employeeId = mEmpModel->data(mEmpModel->index(selected.first().row(), 0)).toLongLong();
    QString name = mEmpModel->data(mEmpModel->index(selected.first().row(), 1)).toString();

    int ret = QMessageBox::question(this, "确认删除",
                                    QString("确定要删除员工 [%1] 吗？\n删除后将同时移除人脸特征。").arg(name),
                                    QMessageBox::Yes | QMessageBox::No);
    if (ret != QMessageBox::Yes) return;

    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isOpen())
    {
        LOG_ERROR("数据库连接失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库连接失败");
        return;
    }
    DatabaseManager dbManager;
    if (!db.transaction())
    {
        LOG_ERROR("开启事务失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库事务启动失败，请重试");
        return;
    }
    try
    {
        if (!dbManager.deleteEmployeeByEmployeeId(db, employeeId))
        {
            db.rollback();
			LOG_ERROR("删除员工信息失败: " + db.lastError().text());
            QMessageBox::warning(this, "结果", "员工信息删除失败，请联系管理员");
            return;
        }
        if (!dbManager.deleteFaceFeatureByEmployeeId(db, employeeId))
        {
            db.rollback();
			LOG_ERROR("删除人脸特征失败: " + db.lastError().text());
            QMessageBox::warning(this, "结果", "人脸特征删除失败，请联系管理员");
            return;
        }
        if (!dbManager.insertDeletedEmployee(db, employeeId))
        {
            db.rollback();
            LOG_ERROR("写入员工删除记录失败: " + db.lastError().text());
            QMessageBox::warning(this, "结果", "写入员工删除记录失败，请联系管理员");
            return;
        }
        if (!db.commit())
        {
            LOG_ERROR("提交事务失败: " + db.lastError().text());
            db.rollback();
            QMessageBox::warning(this, "错误", "数据库提交失败，请重试");
            return;
        }
        onSearchEmpPushButtonClicked();
        emit employeeDeleted(employeeId);
		LOG_INFO("员工信息及人脸特征已成功删除，员工ID: " + QString::number(employeeId));
        QMessageBox::information(this, "结果", "员工信息及人脸特征已成功删除！");
    }
    catch (const std::exception& e)
    {
        db.rollback();
        LOG_ERROR("异常发生，已回滚事务: " + QString::fromStdString(e.what()));
        QMessageBox::critical(this, "错误", "系统异常，请检查日志");
        return;
    }
    catch (...)
    {
        db.rollback();
        LOG_ERROR("未知异常，已回滚事务");
        QMessageBox::critical(this, "错误", "系统异常，请检查日志");
        return;
    }
}

void MainWindow::onQueryAttendancePushButtonClicked()
{
    ui->searchATTLineEdit->clear();
    ui->searchATTStartDateTimeEdit->setDateTime(QDateTime::currentDateTime().addDays(-30));
    ui->searchATTEndDateTimeEdit->setDateTime(QDateTime::currentDateTime());
    ui->searchATTComboBox->clear();
    ui->searchATTComboBox->addItem("全部部门", "");
    mATTModel->clear();
    DatabaseManager dbManager;
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isOpen())
    {
        LOG_ERROR("数据库连接失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库连接失败，请检查配置");
        return;
    }
    QList<QString> deptList;
    if(!dbManager.findEmployeeDepartment(db, deptList))
    {
        QMessageBox::warning(this, "错误", "数据库查询错误，无法加载部门列表");
        LOG_ERROR("考勤记录页面: 查询数据库员工部门列表失败");
    }
    else
    {
        for(auto dept: deptList)
        {
            if (!dept.isEmpty()) ui->searchATTComboBox->addItem(dept, dept);
        }
    }
    ui->stackedWidget->setCurrentWidget(ui->attendanceRecordPage);
}

void MainWindow::onAiAnalysisPushButtonClicked()
{
    ui->stackedWidget->setCurrentWidget(ui->aiAnalysisPage);
}

void MainWindow::onReturnHomePushButtonClicked()
{
    ui->stackedWidget->setCurrentWidget(ui->homePage);
}

void MainWindow::onSearchEmpPushButtonClicked()
{
    QString keyword = ui->searchEmpLineEdit->text().trimmed();
    QString dept = ui->searchEmpComboBox->currentData().toString();
    QDateTime start = ui->searchEmpStartDateTimeEdit->dateTime();
    QDateTime end = ui->searchEmpEndDateTimeEdit->dateTime();

    QMap<QString, QVariant> bindParams;
    QString sql = "SELECT employee_id, employee_name, gender, department, phone_number, updated_at, created_at FROM employees WHERE 1=1";
    if (!keyword.isEmpty())
    {
        sql += " AND (CAST(employee_id AS TEXT) LIKE :keyword OR employee_name LIKE :keyword)";
        bindParams[":keyword"] = "%" + keyword + "%";
    }
    if (!dept.isEmpty())
    {
        sql += " AND department = :dept";
        bindParams[":dept"] = dept;
    }
    if (!start.isNull())
    {
        sql += " AND created_at >= :start";
        bindParams[":start"] = start.toString("yyyy-MM-dd hh:mm:ss");
    }
    if (!end.isNull())
    {
        QDateTime endPlus = end.addDays(1);
        sql += " AND created_at < :end";
        bindParams[":end"] = endPlus.toString("yyyy-MM-dd hh:mm:ss");
    }
    sql += " ORDER BY created_at DESC";
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isOpen())
    {
        LOG_ERROR("数据库连接失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库连接失败，请检查配置");
        return;
    }
    QSqlQuery query(db);
    query.prepare(sql);
    for (auto it = bindParams.begin(); it != bindParams.end(); ++it)
    {
        query.bindValue(it.key(), it.value());
    }
    if (!query.exec())
    {
        LOG_ERROR("考勤查询失败: " + query.lastError().text());
        QMessageBox::warning(this, "错误", "查询员工信息失败，请返回首页查看日志信息");
        return;
    }
	LOG_INFO("查询员工信息成功，返回记录数: " + QString::number(query.size()));
    mEmpModel->setQuery(query);
    mEmpModel->setHeaderData(0, Qt::Horizontal, "员工编号");
    mEmpModel->setHeaderData(1, Qt::Horizontal, "员工姓名");
    mEmpModel->setHeaderData(2, Qt::Horizontal, "性别");
    mEmpModel->setHeaderData(3, Qt::Horizontal, "部门");
    mEmpModel->setHeaderData(4, Qt::Horizontal, "电话号码");
    mEmpModel->setHeaderData(5, Qt::Horizontal, "更新时间");
    mEmpModel->setHeaderData(6, Qt::Horizontal, "创建时间");
    ui->employeeRecordTableView->setModel(mEmpModel);
    ui->employeeRecordTableView->resizeColumnsToContents();
}

void MainWindow::onSearchATTPushButtonClicked()
{
    QString keyword = ui->searchATTLineEdit->text().trimmed();
    QString dept = ui->searchATTComboBox->currentData().toString();
    QDateTime start = ui->searchATTStartDateTimeEdit->dateTime();
    QDateTime end = ui->searchATTEndDateTimeEdit->dateTime();

    QMap<QString, QVariant> bindParams;
    QString sql = "SELECT employee_id, employee_name, department, check_time FROM attendance WHERE 1=1";
    if (!keyword.isEmpty())
    {
        sql += " AND (CAST(employee_id AS TEXT) LIKE :keyword OR employee_name LIKE :keyword)";
        bindParams[":keyword"] = "%" + keyword + "%";
    }
    if (!dept.isEmpty())
    {
        sql += " AND department = :dept";
        bindParams[":dept"] = dept;
    }
    if (!start.isNull())
    {
        sql += " AND check_time >= :start";
        bindParams[":start"] = start.toString("yyyy-MM-dd hh:mm:ss");
    }
    if (!end.isNull())
    {
        QDateTime endPlus = end.addDays(1);
        sql += " AND check_time < :end";
        bindParams[":end"] = endPlus.toString("yyyy-MM-dd hh:mm:ss");
    }
    sql += " ORDER BY check_time DESC";
    QSqlDatabase db = SqlConnPool::instance().getConn();
    if (!db.isOpen())
    {
		LOG_ERROR("数据库连接失败: " + db.lastError().text());
        QMessageBox::warning(this, "错误", "数据库连接失败，请检查配置");
        return;
    }
    QSqlQuery query(db);
    query.prepare(sql);
    for (auto it = bindParams.begin(); it != bindParams.end(); ++it)
    {
        query.bindValue(it.key(), it.value());
    }
    if (!query.exec())
    {
        LOG_ERROR("考勤查询失败: " + query.lastError().text());
        QMessageBox::warning(this, "错误", "查询考勤记录失败，请返回首页查看日志信息");
        return;
    }
	LOG_INFO("查询考勤记录成功，返回记录数: " + QString::number(query.size()));
    mATTModel->setQuery(query);
    mATTModel->setHeaderData(0, Qt::Horizontal, "员工编号");
    mATTModel->setHeaderData(1, Qt::Horizontal, "员工姓名");
    mATTModel->setHeaderData(2, Qt::Horizontal, "部门");
    mATTModel->setHeaderData(3, Qt::Horizontal, "签到时间");
    ui->attendanceTableView->setModel(mATTModel);
    ui->attendanceTableView->resizeColumnsToContents();
}

void MainWindow::onSendAnalysisPushButtonClicked()
{
    QString question = ui->questionTextEdit->toPlainText().trimmed();  // 假设您的输入框名为 textEdit
    if (question.isEmpty())
    {
        QMessageBox::warning(this, "提示", "请先输入您的问题");
        return;
    }
    ui->questionTextEdit->clear();
    // 显示用户消息
    ChatBubbleWidget *bubble = new ChatBubbleWidget(ChatBubbleWidget::MessageType::User);
    QListWidgetItem *item = new QListWidgetItem();
    ui->msgListWidget->addItem(item);
    ui->msgListWidget->setItemWidget(item,bubble);
    bubble->setText(question);
    item->setSizeHint(bubble->sizeHint());
    ui->msgListWidget->scrollToBottom();
    // 显示等待消息
    showWaitingMessage();
    // 暂时禁用按钮
    ui->sendAnalysisPushButton->setEnabled(false);
    // 发送给 AI 管理器
    mAiManager->sendQuestion(question);
}

void MainWindow::showWaitingMessage()
{
    if (mWaitMsgItem) return;
    mWaitMsgLabel = new QLabel("⏳ 请稍等，AI正在进行分析中...", ui->msgListWidget);
    mWaitMsgLabel->setStyleSheet("font-style: italic; font-size: 10px; color: #999;");
    mWaitMsgLabel->setAlignment(Qt::AlignCenter);

    mWaitMsgWidget = new QWidget(ui->msgListWidget);
    QHBoxLayout *layout = new QHBoxLayout(mWaitMsgWidget);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->addStretch();
    layout->addWidget(mWaitMsgLabel);
    layout->addStretch();

    mWaitMsgItem = new QListWidgetItem();
    mWaitMsgItem->setSizeHint(mWaitMsgWidget->sizeHint());
    ui->msgListWidget->addItem(mWaitMsgItem);
    ui->msgListWidget->setItemWidget(mWaitMsgItem, mWaitMsgWidget);
    ui->msgListWidget->scrollToBottom();
}

void MainWindow::removeWaitingMessage()
{
    if (!mWaitMsgItem) return;
    delete mWaitMsgItem;
    mWaitMsgItem = nullptr;
    mWaitMsgWidget = nullptr;
    mWaitMsgLabel = nullptr;
    ui->msgListWidget->scrollToBottom();
}

