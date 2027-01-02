/* U1 · 主框架：QMainWindow + 页签 + 顶部用户/景区下拉 + 状态栏。
 * 验收：页能切；切景区不崩；状态栏显示「n 顶点 / m 边」。
 * 各页签内容（推荐/导航/场所/日记）由 U2–U6 填充，此处先放占位页。 */
#ifndef UI_MAINWINDOW_H
#define UI_MAINWINDOW_H

#include <QMainWindow>
#include <QVector>

class QComboBox;
class QTabWidget;
class QLabel;
class DbManager;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(DbManager *db, QWidget *parent = nullptr);
    ~MainWindow() override;

    /* 当前选中景区的 site_id；-1 表示未选择 */
    int current_site_id() const;

private slots:
    void on_site_changed(int index);
    void on_user_changed(int index);

private:
    void build_ui();
    void load_users();
    void load_sites();
    void update_status_bar();

    DbManager *m_db = nullptr;

    QComboBox  *m_user_combo = nullptr;
    QComboBox  *m_site_combo = nullptr;
    QTabWidget *m_tabs = nullptr;
    QLabel     *m_status_label = nullptr;

    QVector<int> m_site_ids;   /* 与 m_site_combo 行一一对应的 site_id */
};

#endif /* UI_MAINWINDOW_H */
