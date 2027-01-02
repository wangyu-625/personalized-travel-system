/* 程序入口：Qt6 就绪时启动 U1 主框架；未安装 Qt6 时退化为控制台空壳，
 * 保证 W1 起「无 Qt 也能 cmake --build」的性质不被破坏。
 *
 * 数据库路径：argv[1] 覆盖，默认相对当前工作目录的 data/travel.db。
 * 打开失败不阻止启动（景区下拉为空、状态栏提示未选择景区），便于无库联调 UI。 */
#ifdef HAVE_QT6
#include <QApplication>
#include <cstdio>

#include "dbmanager.h"
#include "ui/mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    const char *db_path = (argc > 1) ? argv[1] : "data/travel.db";
    DbManager *db = dbmanager_open(db_path, nullptr);
    if (!db) {
        std::fprintf(stderr, "[warn] cannot open db '%s' (running without data)\n", db_path);
    }

    MainWindow win(db);
    win.show();
    const int rc = app.exec();

    dbmanager_close(db);
    return rc;
}
#else
#include <iostream>

int main()
{
    std::cout << "PersonalizedTravelSystem W0 stub (algo_core linked; Qt6 not found)." << std::endl;
    return 0;
}
#endif
