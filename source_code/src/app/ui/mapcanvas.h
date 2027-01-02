/* U2 · 地图画布：QPainter 绘制顶点/边，支持 y 轴翻转的坐标变换、路径高亮与缩放。
 *
 * 设计要点：
 *   - 不持有图所有权：set_graph 传入 const Graph*，切换景区时由上层重建；
 *   - 坐标变换：图坐标为米制局部坐标（y 向上），屏幕 y 向下，需翻转；
 *     自动按顶点包围盒等比适配控件并留边距，缩放用 m_zoom 叠加；
 *   - set_path 传入顶点 id 序列，paintEvent 依次高亮连线；
 *   - 顶点按 vtype 着色（0 路口 / 1 建筑 / 2 设施 / 3 出入口）。
 *
 * 不用 Q_OBJECT：无自定义信号/槽，缩放走公有方法，避免 MOC，便于单测离屏渲染。 */
#ifndef UI_MAPCANVAS_H
#define UI_MAPCANVAS_H

#include <QWidget>
#include <QVector>
#include <QSet>
#include "types.h"

class MapCanvas : public QWidget {
public:
    explicit MapCanvas(QWidget *parent = nullptr);

    /* 注入当前图（不持有所有权）。g 可为 nullptr 表示无图。 */
    void set_graph(const Graph *g);

    /* 高亮一条路径：传入顶点 id 序列（按访问顺序）。空序列清除高亮。 */
    void set_path(const QVector<int> &vids);
    void clear_path();

    /* 缩放与视图 */
    void zoom_in();
    void zoom_out();
    void reset_view();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    void recompute_bounds();
    QPointF to_screen(double gx, double gy) const;

    const Graph *m_graph = nullptr;

    QVector<int> m_path;          /* 高亮路径的顶点 id 序列 */
    QSet<int>   m_path_set;       /* 路径顶点集合，O(1) 判定是否高亮 */

    double m_zoom = 1.0;          /* 缩放系数（叠加在自动适配之上） */

    /* 顶点包围盒（米制），set_graph 时计算一次 */
    double m_min_x = 0, m_max_x = 0, m_min_y = 0, m_max_y = 0;
    bool   m_has_bounds = false;

    /* paintEvent 起始时计算的投影参数，供 to_screen 使用 */
    double m_proj_scale = 1.0;   /* 像素/米 */
    double m_proj_ox = 0, m_proj_oy = 0;
};

#endif /* UI_MAPCANVAS_H */
