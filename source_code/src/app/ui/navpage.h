/* U4 · 导航页：路线规划交互骨架。
 *
 * 控件：起点/终点下拉、策略单选（距离/时间/多交通）、出发时刻、多点模式勾选、
 *       规划按钮、地图画布（复用 U2 MapCanvas）、路径详情表。
 * 交互：点「规划路径」→ 计算路径 → canvas->set_path 高亮 + 填充详情表。
 *
 * 现状（W3 骨架）：路径计算用占位 BFS（最少边数），待 A 的 Dijkstra/分层图
 * 交付后换为 RouteService::plan_single；策略与出发时刻的差异化也随真实算法生效。
 *
 * 不用 Q_OBJECT：全部用 lambda/PMF 连接，无自定义信号槽，避免 MOC。 */
#ifndef UI_NAVPAGE_H
#define UI_NAVPAGE_H

#include <QWidget>
#include <QVector>
#include "types.h"

class QComboBox;
class QRadioButton;
class QSpinBox;
class QCheckBox;
class QPushButton;
class QTableWidget;
class QButtonGroup;
class MapCanvas;

class NavigationPage : public QWidget {
public:
    explicit NavigationPage(QWidget *parent = nullptr);

    /* 更新当前图并重填起终点下拉（切换景区时由上层调用）。g 可为 nullptr。 */
    void set_graph(const Graph *g);

    const MapCanvas *canvas() const { return m_canvas; }

private:
    void build_ui();
    void refresh_endpoints();
    void plan_route();

    const Graph *m_graph = nullptr;

    QComboBox    *m_start = nullptr;
    QComboBox    *m_end = nullptr;
    QButtonGroup *m_strategy_group = nullptr;
    QRadioButton *m_str_dist = nullptr;
    QRadioButton *m_str_time = nullptr;
    QRadioButton *m_str_multi = nullptr;
    QSpinBox     *m_hour = nullptr;
    QCheckBox    *m_multipoint = nullptr;
    QPushButton  *m_plan_btn = nullptr;
    MapCanvas    *m_canvas = nullptr;
    QTableWidget *m_table = nullptr;
};

#endif /* UI_NAVPAGE_H */
