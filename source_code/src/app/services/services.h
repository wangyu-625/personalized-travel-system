/* S6 · 四个业务 Service 壳。
 *
 * 定位：界面只调这些 Service（Qt 类型进、Qt 类型出），Service 内部完成
 * 「Qt -> C -> 算法 -> C -> Qt」的转换。界面永不见 const Graph* / char*。
 *
 * 现状（W3）：
 *   - DiaryService 已可用（底层 dbmanager 落地）；
 *   - Route / Facility / Recommend 为壳：接口与转换已就绪，算法调用待
 *     A 的 Dijkstra/路径重构、B 的 Top-K 交付后接线（标 TODO）。 */
#ifndef SERVICES_SERVICES_H
#define SERVICES_SERVICES_H

#include "viewtypes.h"
#include "types.h"

class DbManager;  /* 前置声明，避免在头文件引入 dbmanager.h 的 C 细节 */

/* ---------------- 路线规划（导航页） ---------------- */
class RouteService {
public:
    /* 注入当前 site 的图与顶点元数据（不持有所有权，切换 site 时由上层重建） */
    void set_context(const Graph *g, const QVector<VertexMeta> *meta)
    { m_graph = g; m_meta = meta; }

    /* 单起点->单终点；strategy: 0 距离 / 1 时间 / 2 多交通；hour 出发时刻 */
    QVector<PathPoint> plan_single(int src_vid, int dst_vid, int strategy, int hour);
    /* 单起点->多途经点（TSP 近似），返回合并回路 */
    QVector<PathPoint> plan_multi(int src_vid, const QVector<int> &targets, int hour);

    bool ready() const { return m_graph != nullptr; }
private:
    const Graph           *m_graph = nullptr;
    const QVector<VertexMeta> *m_meta = nullptr;
};

/* ---------------- 场所查询（场所页） ---------------- */
class FacilityService {
public:
    void set_context(const Graph *g, const QVector<VertexMeta> *meta)
    { m_graph = g; m_meta = meta; }

    /* 按路径距离取附近 k 个设施；category 为空则不过滤；radius<=0 不限 */
    QVector<PlaceItem> nearby(int src_vid, const QString &category,
                              double radius, int k);
    bool ready() const { return m_graph != nullptr; }
private:
    const Graph              *m_graph = nullptr;
    const QVector<VertexMeta> *m_meta = nullptr;
};

/* ---------------- 推荐（推荐页） ---------------- */
class RecommendService {
public:
    /* Top-10：mode 0 热度 / 1 评分 / 2 兴趣。meta 提供名称/类别 */
    QVector<PlaceItem> top10(int site_id, int user_id, int mode,
                             const QVector<VertexMeta> &meta);
};

/* ---------------- 日记（日记与检索页，底层 dbmanager，已可用） ---------------- */
class DiaryService {
public:
    explicit DiaryService(DbManager *db) : m_db(db) {}

    int  create(int author_id, const QString &title, int destination_id,
                const QString &tags, const QString &content,
                const QString &media_paths, const QString &compress_dir);
    bool get(int diary_id, QString &title, QString &tags, QString &content,
             int &author_id, int &destination_id, int &views, double &avg_rating);
    bool update(int diary_id, int author_id, const QString &title,
                const QString &tags, const QString &content,
                const QString &compress_dir);
    bool remove(int diary_id, int author_id);
    bool bump_views(int diary_id);
    bool rate(int diary_id, int user_id, int score);

private:
    DbManager *m_db = nullptr;
};

#endif /* SERVICES_SERVICES_H */
