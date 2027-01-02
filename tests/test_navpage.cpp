/* U4 NavigationPage 交互验证：设起终点 -> 点规划 -> 校验详情表 + set_path 高亮，
 * 并离屏渲染 PNG 供人工读图核对。
 *
 * 手工编译（需 Qt6，mapcanvas/navpage 均无 Q_OBJECT，无需 MOC）：
 *   g++ -std=c++17 -fPIC -I<inc> -I<src/app> -I<qt6 inc> test_navpage.cpp \
 *       navpage.cpp mapcanvas.cpp -lQt6Widgets -lQt6Gui -lQt6Core -o test_navpage.exe
 * 运行：QT_QPA_PLATFORM=offscreen ./test_navpage.exe <outdir>
 */
#include <QApplication>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QTableWidget>
#include <QImage>
#include <QPainter>
#include <QDir>
#include <cstdio>

#include "ui/navpage.h"
#include "ui/demo_graph.h"

static bool render_widget(QWidget &w, int width, int height, const QString &path)
{
    w.resize(width, height);
    QImage img(width, height, QImage::Format_ARGB32);
    img.fill(qRgb(250, 250, 252));
    QPainter p(&img);
    w.render(&p);
    p.end();
    return img.save(path);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString outdir = (argc > 1) ? argv[1] : ".";
    QDir().mkpath(outdir);

    Graph g;
    if (!build_demo_graph(12, 16, 50.0, &g)) { printf("FAIL graph\n"); return 1; }

    NavigationPage nav;
    nav.set_graph(&g);

    /* 起点=顶点0（左上角），终点=顶点191（右下角），跨半张图 */
    QList<QComboBox*> combos = nav.findChildren<QComboBox*>();
    if (combos.size() < 2) { printf("FAIL: combos=%d\n", combos.size()); return 1; }
    combos[0]->setCurrentIndex(0);
    combos[1]->setCurrentIndex(191);

    /* 渲染：规划前（无高亮） */
    render_widget(nav, 1000, 760, outdir + "/nav_before.png");

    /* 点击规划按钮，触发 plan_route -> set_path */
    QPushButton *plan = nav.findChild<QPushButton*>(QStringLiteral("nav_plan"));
    if (!plan) { printf("FAIL: plan button not found\n"); return 1; }
    plan->click();

    /* 校验详情表已填充（顶点0->191 在网格上约需 15+11=26 步，含两端点 27 行） */
    QTableWidget *table = nav.findChild<QTableWidget*>();
    int rows = table ? table->rowCount() : -1;
    printf("detail table rows=%d (期望 >20)\n", rows);
    bool table_ok = rows > 20;

    /* 渲染：规划后（应有红色路径高亮） */
    bool ok = render_widget(nav, 1000, 760, outdir + "/nav_after.png");
    printf("nav_after saved=%d\n", ok);

    /* 多点模式闭环测试 */
    QCheckBox *mp = nav.findChild<QCheckBox*>();
    if (mp) {
        mp->setChecked(true);
        plan->click();
        int rows2 = table ? table->rowCount() : -1;
        printf("multipoint rows=%d (应约为单程 2 倍，形成闭环)\n", rows2);
        render_widget(nav, 1000, 760, outdir + "/nav_multipoint.png");
    }

    free_demo_graph(&g);
    printf(table_ok ? "TABLE-OK\n" : "TABLE-FAIL\n");
    printf("DONE\n");
    return table_ok ? 0 : 1;
}
