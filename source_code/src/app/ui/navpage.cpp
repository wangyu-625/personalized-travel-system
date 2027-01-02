/* U4 · 导航页实现。见 navpage.h。 */
#include "navpage.h"
#include "mapcanvas.h"

#include <QComboBox>
#include <QRadioButton>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QButtonGroup>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <algorithm>

/* ---------------------------------------------------------------------------
 * 占位最短路：BFS 最少边数。仅用于在 A 的 Dijkstra 交付前打通「起终点 -> 路径
 * -> set_path 高亮」的交互链路；它忽略权重/拥挤度/交通方式，不是交付算法。
 * TODO(W4+): 替换为 RouteService::plan_single（Dijkstra + 拥挤度 + 分层图）。
 * ------------------------------------------------------------------------ */
static QVector<int> placeholder_bfs_path(const Graph *g, int start, int goal)
{
    QVector<int> path;
    if (!g || g->n <= 0 || start < 0 || start >= g->n || goal < 0 || goal >= g->n)
        return path;
    if (start == goal) { path.push_back(start); return path; }

    QVector<int>  prev((size_t)g->n, -1);
    QVector<char> visited((size_t)g->n, 0);
    QVector<int>  q;
    q.reserve(g->n);
    q.push_back(start);
    visited[(size_t)start] = 1;

    for (int i = 0; i < (int)q.size(); ++i) {
        const int u = q[(size_t)i];
        for (int e = g->head[u]; e != -1; e = g->next[e]) {
            const int v = g->to[e];
            if (v < 0 || v >= g->n || visited[(size_t)v]) continue;
            visited[(size_t)v] = 1;
            prev[(size_t)v] = u;
            q.push_back(v);
        }
    }
    if (!visited[(size_t)goal]) return path;   /* 不可达 */

    for (int cur = goal; cur != -1; cur = prev[(size_t)cur]) {
        path.push_back(cur);
        if (cur == start) break;
    }
    std::reverse(path.begin(), path.end());
    return path;
}

NavigationPage::NavigationPage(QWidget *parent) : QWidget(parent)
{
    build_ui();
}

void NavigationPage::build_ui()
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);

    /* ---- 路线规划控制行 ---- */
    QHBoxLayout *ctrl = new QHBoxLayout();
    ctrl->addWidget(new QLabel(QStringLiteral("起点:"), this));
    m_start = new QComboBox(this);
    ctrl->addWidget(m_start);
    ctrl->addWidget(new QLabel(QStringLiteral("终点:"), this));
    m_end = new QComboBox(this);
    ctrl->addWidget(m_end);

    ctrl->addSpacing(12);
    ctrl->addWidget(new QLabel(QStringLiteral("策略:"), this));
    m_str_dist  = new QRadioButton(QStringLiteral("最短距离"), this);
    m_str_time  = new QRadioButton(QStringLiteral("最短时间"), this);
    m_str_multi = new QRadioButton(QStringLiteral("多交通"), this);
    m_str_dist->setChecked(true);
    m_strategy_group = new QButtonGroup(this);
    m_strategy_group->addButton(m_str_dist);
    m_strategy_group->addButton(m_str_time);
    m_strategy_group->addButton(m_str_multi);
    ctrl->addWidget(m_str_dist);
    ctrl->addWidget(m_str_time);
    ctrl->addWidget(m_str_multi);

    ctrl->addSpacing(12);
    ctrl->addWidget(new QLabel(QStringLiteral("出发:"), this));
    m_hour = new QSpinBox(this);
    m_hour->setRange(0, 23);
    m_hour->setValue(8);
    m_hour->setSuffix(QStringLiteral(" 时"));
    ctrl->addWidget(m_hour);

    m_multipoint = new QCheckBox(QStringLiteral("多点模式"), this);
    ctrl->addWidget(m_multipoint);

    m_plan_btn = new QPushButton(QStringLiteral("规划路径"), this);
    m_plan_btn->setObjectName(QStringLiteral("nav_plan"));  /* 供测试定位 */
    ctrl->addWidget(m_plan_btn);
    ctrl->addStretch();
    root->addLayout(ctrl);

    /* ---- 画布工具行（缩放） ---- */
    QHBoxLayout *toolrow = new QHBoxLayout();
    QPushButton *b_in  = new QPushButton(QStringLiteral("放大 +"), this);
    QPushButton *b_out = new QPushButton(QStringLiteral("缩小 -"), this);
    QPushButton *b_reset = new QPushButton(QStringLiteral("重置视图"), this);
    toolrow->addWidget(b_in);
    toolrow->addWidget(b_out);
    toolrow->addWidget(b_reset);
    toolrow->addStretch();
    toolrow->addWidget(new QLabel(
        QStringLiteral("占位网格图（待 A9/B9 接入真实图；路径为占位 BFS）"), this));
    root->addLayout(toolrow);

    /* ---- 地图画布 ---- */
    m_canvas = new MapCanvas(this);
    root->addWidget(m_canvas, 1);

    /* ---- 路径详情表 ---- */
    m_table = new QTableWidget(0, 4, this);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("步骤"), QStringLiteral("顶点"),
         QStringLiteral("坐标(米)"), QStringLiteral("说明")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMaximumHeight(180);
    root->addWidget(m_table);

    /* ---- 连接 ---- */
    connect(m_plan_btn, &QPushButton::clicked, this, [this]() { plan_route(); });
    connect(b_in,  &QPushButton::clicked, m_canvas, &MapCanvas::zoom_in);
    connect(b_out, &QPushButton::clicked, m_canvas, &MapCanvas::zoom_out);
    connect(b_reset, &QPushButton::clicked, m_canvas, &MapCanvas::reset_view);
    /* 起终点变化时清除旧高亮，避免误导 */
    connect(m_start, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { m_canvas->clear_path(); m_table->setRowCount(0); });
    connect(m_end, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { m_canvas->clear_path(); m_table->setRowCount(0); });
}

void NavigationPage::set_graph(const Graph *g)
{
    m_graph = g;
    refresh_endpoints();
    m_canvas->set_graph(g);
    m_table->setRowCount(0);
}

void NavigationPage::refresh_endpoints()
{
    const int prev_start = m_start->currentData().toInt();
    const int prev_end   = m_end->currentData().toInt();

    m_start->clear();
    m_end->clear();
    if (!m_graph || m_graph->n <= 0) return;

    for (int v = 0; v < m_graph->n; ++v) {
        const QString label = QStringLiteral("顶点 %1").arg(v);
        m_start->addItem(label, v);
        m_end->addItem(label, v);
    }
    /* 尽量恢复原选择 */
    const int si = m_start->findData(prev_start);
    const int ei = m_end->findData(prev_end);
    m_start->setCurrentIndex(si >= 0 ? si : 0);
    m_end->setCurrentIndex(ei >= 0 ? ei : qMin(1, m_graph->n - 1));
}

void NavigationPage::plan_route()
{
    if (!m_graph || m_graph->n <= 0) return;
    const int start = m_start->currentData().toInt();
    const int goal  = m_end->currentData().toInt();

    QVector<int> path = placeholder_bfs_path(m_graph, start, goal);

    /* 多点模式（占位演示闭环）：去程 + 原路返回，形成闭合回路。
     * TODO(W5): 换成 C5 最近邻 + 2-opt 的真实多点回路。 */
    if (m_multipoint->isChecked() && path.size() >= 2) {
        for (int i = (int)path.size() - 2; i >= 0; --i)
            path.push_back(path[(size_t)i]);
    }

    m_canvas->set_path(path);

    /* 填充详情表 */
    m_table->setRowCount(0);
    for (int i = 0; i < (int)path.size(); ++i) {
        const int v = path[(size_t)i];
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(QString::number(i + 1)));
        m_table->setItem(row, 1, new QTableWidgetItem(QString::number(v)));
        const QString coord = QStringLiteral("(%1, %2)")
            .arg(m_graph->vx[v], 0, 'f', 1).arg(m_graph->vy[v], 0, 'f', 1);
        m_table->setItem(row, 2, new QTableWidgetItem(coord));
        QString note;
        if (i == 0) note = QStringLiteral("起点");
        else if (i == (int)path.size() - 1) note = QStringLiteral("终点");
        m_table->setItem(row, 3, new QTableWidgetItem(note));
    }
}
