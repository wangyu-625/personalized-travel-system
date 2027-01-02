/* U1 · 主框架实现。见 mainwindow.h。 */
#include "mainwindow.h"
#include "dbmanager.h"
#include "mapcanvas.h"
#include "demo_graph.h"

#include <QComboBox>
#include <QTabWidget>
#include <QLabel>
#include <QStatusBar>
#include <QToolBar>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <cstring>
#include <cstdlib>

MainWindow::MainWindow(DbManager *db, QWidget *parent)
    : QMainWindow(parent), m_db(db)
{
    /* U2 占位演示图：A9 graph_io / B9 导入就绪前，导航页画布先画网格占位顶点 */
    std::memset(&m_demo_graph, 0, sizeof(m_demo_graph));
    build_demo_graph(12, 16, 50.0, &m_demo_graph);

    build_ui();
    load_users();
    load_sites();
    update_status_bar();
}

MainWindow::~MainWindow()
{
    free_demo_graph(&m_demo_graph);
}

void MainWindow::build_ui()
{
    setWindowTitle(QStringLiteral("基于大模型的个性化旅游系统"));
    resize(1100, 720);

    /* 顶部工具条：用户下拉 + 景区下拉 */
    QToolBar *bar = addToolBar(QStringLiteral("top"));
    bar->setMovable(false);

    bar->addWidget(new QLabel(QStringLiteral(" 用户: ")));
    m_user_combo = new QComboBox(this);
    bar->addWidget(m_user_combo);
    connect(m_user_combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::on_user_changed);

    {
        QWidget *spacer = new QWidget(bar);
        spacer->setFixedWidth(24);
        bar->addWidget(spacer);
    }
    bar->addWidget(new QLabel(QStringLiteral(" 景区: ")));
    m_site_combo = new QComboBox(this);
    bar->addWidget(m_site_combo);
    connect(m_site_combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::on_site_changed);

    /* 中央：四个页签。导航页接入 U2 地图画布，其余暂为占位（U3–U6 填充）。 */
    m_tabs = new QTabWidget(this);
    m_tabs->addTab(new QLabel(QStringLiteral("推荐页（U3）")), QStringLiteral("推荐"));
    m_tabs->addTab(build_nav_tab(), QStringLiteral("导航"));
    m_tabs->addTab(new QLabel(QStringLiteral("场所查询页（U5）")), QStringLiteral("场所查询"));
    m_tabs->addTab(new QLabel(QStringLiteral("日记与检索页（U6）")), QStringLiteral("日记"));
    setCentralWidget(m_tabs);

    /* 状态栏：右侧常驻「n 顶点 / m 边」 */
    m_status_label = new QLabel(QStringLiteral("未选择景区"), this);
    statusBar()->addPermanentWidget(m_status_label);
}

/* U2 导航页：地图画布 + 缩放按钮。当前画占位网格图，待真实图数据接入。 */
QWidget *MainWindow::build_nav_tab()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *lay = new QVBoxLayout(page);
    lay->setContentsMargins(6, 6, 6, 6);

    /* 顶部按钮行：放大 / 缩小 / 重置 + 提示 */
    QHBoxLayout *btnrow = new QHBoxLayout();
    QPushButton *b_in  = new QPushButton(QStringLiteral("放大 +"), page);
    QPushButton *b_out = new QPushButton(QStringLiteral("缩小 -"), page);
    QPushButton *b_reset = new QPushButton(QStringLiteral("重置视图"), page);
    btnrow->addWidget(b_in);
    btnrow->addWidget(b_out);
    btnrow->addWidget(b_reset);
    btnrow->addStretch();
    btnrow->addWidget(new QLabel(QStringLiteral("占位网格图（12×16，待 A9/B9 接入真实图）"), page));
    lay->addLayout(btnrow);

    /* 画布 */
    m_map_canvas = new MapCanvas(page);
    m_map_canvas->set_graph(&m_demo_graph);
    lay->addWidget(m_map_canvas, 1);

    connect(b_in,  &QPushButton::clicked, m_map_canvas, &MapCanvas::zoom_in);
    connect(b_out, &QPushButton::clicked, m_map_canvas, &MapCanvas::zoom_out);
    connect(b_reset, &QPushButton::clicked, m_map_canvas, &MapCanvas::reset_view);

    return page;
}

void MainWindow::load_users()
{
    if (!m_db) return;
    char **names = nullptr;
    int n = 0;
    if (dbmanager_list_users(m_db, &names, &n) != DB_OK) return;
    for (int i = 0; i < n; ++i) {
        m_user_combo->addItem(QString::fromUtf8(names[i]));
        free(names[i]);
    }
    free(names);
}

void MainWindow::load_sites()
{
    if (!m_db) return;
    int *ids = nullptr;
    char **names = nullptr;
    int n = 0;
    if (dbmanager_list_sites(m_db, &ids, &names, &n) != DB_OK) return;

    m_site_ids.clear();
    m_site_combo->clear();
    for (int i = 0; i < n; ++i) {
        m_site_combo->addItem(QString::fromUtf8(names[i]));
        m_site_ids.append(ids[i]);
        free(names[i]);
    }
    free(ids);
    free(names);
}

int MainWindow::current_site_id() const
{
    const int idx = m_site_combo ? m_site_combo->currentIndex() : -1;
    if (idx < 0 || idx >= m_site_ids.size()) return -1;
    return m_site_ids[idx];
}

void MainWindow::on_site_changed(int index)
{
    (void)index;
    update_status_bar();
    /* TODO(W3+): A9 graph_io 就绪后，这里按 current_site_id() 重建当前图，
     * 并通知 Route/Facility Service set_context。 */
}

void MainWindow::on_user_changed(int index)
{
    (void)index;
    /* TODO: 记录当前登录/操作用户，供推荐页兴趣策略与日记作者使用。 */
}

void MainWindow::update_status_bar()
{
    if (!m_status_label) return;
    const int site = current_site_id();
    if (!m_db || site < 0) {
        m_status_label->setText(QStringLiteral("未选择景区"));
        return;
    }
    int nv = 0, ne = 0;
    if (dbmanager_site_graph_size(m_db, site, &nv, &ne) != DB_OK) {
        m_status_label->setText(QStringLiteral("景区数据读取失败"));
        return;
    }
    m_status_label->setText(QStringLiteral("%1 顶点 / %2 边").arg(nv).arg(ne));
}
