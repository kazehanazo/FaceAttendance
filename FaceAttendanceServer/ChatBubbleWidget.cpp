#include "ChatBubbleWidget.h"

ChatBubbleWidget::ChatBubbleWidget(MessageType type, QWidget *parent): QWidget(parent), mType(type)
{
    mTextBrowser = new QTextBrowser(this);
    mTextBrowser->setReadOnly(true);
    // 不显示滚动条
    mTextBrowser->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    mTextBrowser->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff);
    // 禁止 QTextBrowser 自己获得焦点
    mTextBrowser->setFocusPolicy(Qt::NoFocus);
    // 自动换行
    mTextBrowser->setLineWrapMode(QTextEdit::WidgetWidth);
    // 根据内容决定高度
    mTextBrowser->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    // 去掉 document 默认边距
    mTextBrowser->document()->setDocumentMargin(0);
    mBubble = new QFrame(this);
    QVBoxLayout *bubbleLayout = new QVBoxLayout(mBubble);
    bubbleLayout->setContentsMargins(12, 8, 12, 8);
    bubbleLayout->setSpacing(0);
    bubbleLayout->addWidget(mTextBrowser);

    QHBoxLayout *mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(10, 5, 10, 5);
    mainLayout->setSpacing(0);

    if (mType == MessageType::User)
    {
        // 用户消息：右侧
        mBubble->setStyleSheet("QFrame { background-color: #e9ecef; border-radius: 10px; }");
        mTextBrowser->setStyleSheet("QTextBrowser { background: transparent; border: none; font-size: 15px; }");
        mTextBrowser->setAlignment(Qt::AlignRight);
        mainLayout->addStretch();
        mainLayout->addWidget(mBubble);
        // 限制气泡最大宽度
        mBubble->setFixedWidth(300);
        mBubble->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    }
    else
    {
        // AI消息：左侧
        mBubble->setStyleSheet("QFrame { background-color: #aaffff; border-radius: 10px; }");
        mTextBrowser->setStyleSheet("QTextBrowser { background: transparent; border: none; font-size: 15px; }");
        mTextBrowser->setAlignment(Qt::AlignLeft);
        mainLayout->addWidget(mBubble);
        mainLayout->addStretch();
        mBubble->setFixedWidth(600);
        mBubble->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    }
    setLayout(mainLayout);
    // 让 QTextBrowser 根据内容自动调整高度
    mTextBrowser->document()->setDocumentMargin(0);
}

void ChatBubbleWidget::setText(const QString &text)
{
    mTextBrowser->setPlainText(text);
    if(mType == MessageType::User)
    {
        QTextCursor cursor = mTextBrowser->textCursor();
        cursor.select(QTextCursor::Document);
        QTextBlockFormat format;
        format.setAlignment(Qt::AlignRight);
        cursor.mergeBlockFormat(format);
    }
    // 重新计算高度
    updateTextBrowserHeight();
}

void ChatBubbleWidget::appendText(const QString &text)
{
    // 移动到文档末尾
    QTextCursor cursor = mTextBrowser->textCursor();
    cursor.movePosition(QTextCursor::End);
    mTextBrowser->setTextCursor(cursor);
    // 增量追加
    mTextBrowser->insertPlainText(text);
    updateTextBrowserHeight();
}

QString ChatBubbleWidget::text() const
{
    return mTextBrowser->toPlainText();
}

void ChatBubbleWidget::updateTextBrowserHeight()
{
    QTextDocument *doc = mTextBrowser->document();
    // 获取文档实际高度
    qreal height = doc->documentLayout()->documentSize().height();
    int textHeight = qCeil(height) + 2;
    // 设置 QTextBrowser 高度
    mTextBrowser->setFixedHeight(textHeight);
    // 强制内部布局立即重新计算
    if (mBubble->layout()) mBubble->layout()->activate();
    mBubble->adjustSize();
    if (layout()) layout()->activate();
    adjustSize();
    updateGeometry();
}
