/* U2 MapCanvas 离屏渲染验证：用占位网格图 + 一条路径渲染到 PNG，
 * 供人工读图核对坐标变换 / 顶点 / 边 / 路径高亮 / 缩放。
 *
 * 手工编译（需 Qt6）：
 *   g++ -std=c++17 -fPIC -I<include> -I<qt6 inc> test_mapcanvas.cpp mapcanvas.cpp \
 *       -lQt6Widgets -lQt6Gui -lQt6Core -o test_mapcanvas.exe
 * 运行（无显示器环境）：QT_QPA_PLATFORM=offscreen ./test_mapcanvas.exe <outdir>
 */
#include <QApplication>
#include <QImage>
#include <QPainter>
#include <QDir>
#include <QDebug>
#include <cstdio>

#include "ui/mapcanvas.h"
#include "ui/demo_graph.h"

static bool render_to_png(MapCanvas &c, int w, int h, const QString &path)
{
    c.resize(w, h);
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(qRgb(250, 250, 252));
    QPainter p(&img);
    c.render(&p);
    p.end();
    return img.save(path);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString outdir = (argc > 1) ? argv[1] : ".";
    QDir().mkpath(outdir);

    /* 12 行 × 16 列网格，间隔 50 米 */
    Graph g;
    if (!build_demo_graph(12, 16, 50.0, &g)) {
        printf("FAIL: build_demo_graph\n");
        return 1;
    }
    printf("demo graph: n=%d m=%d (期望 n=192)\n", g.n, g.m);

    /* 场景 1：仅图（无路径） */
    {
        MapCanvas c;
        c.set_graph(&g);
        bool ok = render_to_png(c, 900, 600, outdir + "/canvas_graph.png");
        printf("scene1 graph-only saved=%d\n", ok);
    }

    /* 场景 2：图 + 蛇形路径高亮 */
    {
        MapCanvas c;
        c.set_graph(&g);
        QVector<int> path;
        /* 在第 0、2、4 行之间蛇形走 */
        for (int r = 0; r <= 4; ++r) {
            if (r % 2 == 0) {
                for (int col = 0; col < 16; ++col) path.append(r * 16 + col);
            } else {
                for (int col = 15; col >= 0; --col) path.append(r * 16 + col);
            }
        }
        c.set_path(path);
        bool ok = render_to_png(c, 900, 600, outdir + "/canvas_path.png");
        printf("scene2 with-path saved=%d (path len=%d)\n", ok, path.size());
    }

    /* 场景 3：缩放 2 倍 + 路径 */
    {
        MapCanvas c;
        c.set_graph(&g);
        QVector<int> path;
        for (int col = 0; col < 16; ++col) path.append(6 * 16 + col);  /* 中间一行 */
        c.set_path(path);
        c.zoom_in(); c.zoom_in();  /* ~1.56x */
        bool ok = render_to_png(c, 900, 600, outdir + "/canvas_zoom.png");
        printf("scene3 zoom saved=%d\n", ok);
    }

    /* 场景 4：无图（应绘制占位文字，不崩溃） */
    {
        MapCanvas c;
        bool ok = render_to_png(c, 400, 300, outdir + "/canvas_empty.png");
        printf("scene4 empty saved=%d\n", ok);
    }

    free_demo_graph(&g);
    printf("DONE\n");
    return 0;
}
