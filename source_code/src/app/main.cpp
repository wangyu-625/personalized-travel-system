/* W0 可执行空壳：Qt6 就绪时起主窗口，未安装 Qt6 时仅验证 algo_core 可链接。 */
#ifdef HAVE_QT6
#include <QApplication>
#include <QLabel>
#include <QMainWindow>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QMainWindow window;
    window.setWindowTitle(QStringLiteral("基于大模型的个性化旅游系统"));
    window.setCentralWidget(new QLabel(QStringLiteral("W0 空壳：W3 起接入主框架与页签"), &window));
    window.resize(960, 640);
    window.show();
    return app.exec();
}
#else
#include <iostream>

int main()
{
    std::cout << "PersonalizedTravelSystem W0 stub (algo_core linked; Qt6 not found)." << std::endl;
    return 0;
}
#endif
