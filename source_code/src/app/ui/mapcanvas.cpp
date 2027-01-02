/* U2 · 地图画布实现。见 mapcanvas.h。 */
#include "mapcanvas.h"

#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QtMath>
#include <algorithm>

namespace {
const int   kMargin      = 30;    /* 画布四周留白（像素） */
const double kMinSpan    = 1e-6;  /* 包围盒最小跨度，防除零 */
const double kZoomStep   = 1.25;  /* 每次缩放倍率 */
const double kZoomMax    = 20.0;
const double kZoomMin    = 0.2;

/* 顶点按 vtype 着色 */
QColor vertex_color(int vtype)
{
    switch (vtype) {
    case 1:  return QColor(70, 130, 200);   /* 建筑：蓝 */
    case 2:  return QColor(60, 170, 110);   /* 设施：绿 */
    case 3:  return QColor(230, 140, 50);   /* 出入口：橙 */
    default: return QColor(150, 150, 155);  /* 路口：灰 */
    }
}
} // namespace

MapCanvas::MapCanvas(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(320, 240);
    setAutoFillBackground(true);
}

void MapCanvas::set_graph(const Graph *g)
{
    m_graph = g;
    recompute_bounds();
    m_zoom = 1.0;
    update();
}

void MapCanvas::recompute_bounds()
{
    m_has_bounds = false;
    if (!m_graph || m_graph->n <= 0 || !m_graph->vx || !m_graph->vy) return;

    m_min_x = m_max_x = m_graph->vx[0];
    m_min_y = m_max_y = m_graph->vy[0];
    for (int i = 1; i < m_graph->n; ++i) {
        m_min_x = qMin(m_min_x, m_graph->vx[i]);
        m_max_x = qMax(m_max_x, m_graph->vx[i]);
        m_min_y = qMin(m_min_y, m_graph->vy[i]);
        m_max_y = qMax(m_max_y, m_graph->vy[i]);
    }
    m_has_bounds = true;
}

QPointF MapCanvas::to_screen(double gx, double gy) const
{
    /* y 轴翻转：图 y 越大越靠上（屏幕 y 越小） */
    const double sx = m_proj_ox + (gx - m_min_x) * m_proj_scale;
    const double sy = m_proj_oy + (m_max_y - gy) * m_proj_scale;
    return QPointF(sx, sy);
}

void MapCanvas::set_path(const QVector<int> &vids)
{
    m_path = vids;
    m_path_set.clear();
    for (int v : vids) m_path_set.insert(v);
    update();
}

void MapCanvas::clear_path()
{
    m_path.clear();
    m_path_set.clear();
    update();
}

void MapCanvas::zoom_in()
{
    m_zoom = qMin(m_zoom * kZoomStep, kZoomMax);
    update();
}

void MapCanvas::zoom_out()
{
    m_zoom = qMax(m_zoom / kZoomStep, kZoomMin);
    update();
}

void MapCanvas::reset_view()
{
    m_zoom = 1.0;
    update();
}

void MapCanvas::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    update();
}

void MapCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(250, 250, 252));

    if (!m_graph || m_graph->n <= 0 || !m_has_bounds) {
        p.setPen(QColor(140, 140, 145));
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("无图数据"));
        return;
    }

    /* ---- 计算投影参数（等比适配 + 居中 + 缩放） ---- */
    const double gw = qMax(m_max_x - m_min_x, kMinSpan);
    const double gh = qMax(m_max_y - m_min_y, kMinSpan);
    const double avail_w = qMax(width()  - 2 * kMargin, 1);
    const double avail_h = qMax(height() - 2 * kMargin, 1);
    const double base_scale = qMin(avail_w / gw, avail_h / gh);
    m_proj_scale = base_scale * m_zoom;

    const double drawn_w = gw * m_proj_scale;
    const double drawn_h = gh * m_proj_scale;
    m_proj_ox = kMargin + (avail_w - drawn_w) / 2.0;
    m_proj_oy = kMargin + (avail_h - drawn_h) / 2.0;

    const int n = m_graph->n;

    /* ---- 先画所有边（前向星：对每个顶点遍历其出边） ---- */
    p.setPen(QPen(QColor(190, 195, 205), 1.0));
    for (int u = 0; u < n; ++u) {
        const QPointF a = to_screen(m_graph->vx[u], m_graph->vy[u]);
        for (int e = m_graph->head[u]; e != -1; e = m_graph->next[e]) {
            const int v = m_graph->to[e];
            if (v < 0 || v >= n) continue;
            const QPointF b = to_screen(m_graph->vx[v], m_graph->vy[v]);
            p.drawLine(a, b);
        }
    }

    /* ---- 路径高亮：依次连线（粗线） ---- */
    if (m_path.size() >= 2) {
        p.setPen(QPen(QColor(230, 90, 60), 3.0, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i + 1 < m_path.size(); ++i) {
            const int u = m_path[i], v = m_path[i + 1];
            if (u < 0 || u >= n || v < 0 || v >= n) continue;
            p.drawLine(to_screen(m_graph->vx[u], m_graph->vy[u]),
                       to_screen(m_graph->vx[v], m_graph->vy[v]));
        }
    }

    /* ---- 再画顶点（覆盖在边之上） ---- */
    for (int i = 0; i < n; ++i) {
        const QPointF c = to_screen(m_graph->vx[i], m_graph->vy[i]);
        const bool on_path = m_path_set.contains(i);
        const double r = on_path ? 6.0 : 4.0;
        QColor col = on_path ? QColor(230, 90, 60) : vertex_color(m_graph->vtype[i]);
        p.setBrush(col);
        p.setPen(QPen(QColor(255, 255, 255), 1.0));
        p.drawEllipse(c, r, r);
    }
}
