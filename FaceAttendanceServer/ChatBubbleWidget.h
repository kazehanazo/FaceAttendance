#ifndef CHATBUBBLEWIDGET_H
#define CHATBUBBLEWIDGET_H

#include <QWidget>
#include <QString>
#include <QTextBrowser>
#include <QAbstractTextDocumentLayout>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QPalette>
#include <QtMath>

class ChatBubbleWidget: public QWidget
{
    Q_OBJECT
public:
    enum class MessageType
    {
        User,
        AI
    };
    explicit ChatBubbleWidget(MessageType type, QWidget *parent = nullptr);
    // 设置完整文本
    void setText(const QString &text);
    // 在当前文本后面追加内容
    void appendText(const QString &text);
    // 获取当前文本
    QString text() const;

private:
    void updateTextBrowserHeight();

    MessageType mType;
    QFrame *mBubble = nullptr;
    // 使用 QTextBrowser 方便以后扩展 Markdown / 代码显示
    QTextBrowser *mTextBrowser = nullptr;
};

#endif // CHATBUBBLEWIDGET_H
