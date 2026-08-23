#include "MainWindow.h"
#include "ServerConfig.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    if (!ServerConfig::instance().load())
    {
        QMessageBox::critical(nullptr, "Error", "服务器配置文件读取失败！");
        return -1;
    }

    MainWindow w;
    w.show();
    return QApplication::exec();
}
