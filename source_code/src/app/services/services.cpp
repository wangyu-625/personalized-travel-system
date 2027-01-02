/* S6 · Service 实现。见 services.h 的现状说明。 */
#include "services.h"
#include "convert.h"
#include "dbmanager.h"

#include <QByteArray>
#include <cstdlib>

/* ======================================================================
 * DiaryService —— 已可用（底层 dbmanager 落地）。
 * QString 生命周期要点：
 *   入参：先落到 QByteArray 局部变量，再传 constData()，保证调用期间缓冲区存活；
 *         dbmanager 内部用 SQLITE_TRANSIENT 绑定（SQLite 立即拷贝），双重保险。
 *   出参：dbmanager 返回的 char* 必须先用 QString::fromUtf8 拷贝，再 free。
 * ==================================================================== */

int DiaryService::create(int author_id, const QString &title, int destination_id,
                         const QString &tags, const QString &content,
                         const QString &media_paths, const QString &compress_dir)
{
    if (!m_db) return DB_ERR_INVALID_ARG;
    const QByteArray t = title.toUtf8();
    const QByteArray g = tags.toUtf8();
    const QByteArray c = content.toUtf8();
    const QByteArray m = media_paths.toUtf8();
    const QByteArray d = compress_dir.toUtf8();

    int id = 0;
    int rc = dbmanager_create_diary(m_db, author_id, t.constData(), destination_id,
                                    g.constData(), c.constData(), m.constData(),
                                    d.constData(), &id);
    return (rc == DB_OK) ? id : rc;   /* 成功返回新 id(>0)，失败返回负错误码 */
}

bool DiaryService::get(int diary_id, QString &title, QString &tags, QString &content,
                       int &author_id, int &destination_id, int &views, double &avg_rating)
{
    if (!m_db) return false;
    char *t = nullptr, *g = nullptr, *c = nullptr, *ca = nullptr;
    int rc = dbmanager_get_diary(m_db, diary_id, &t, &g, &c,
                                 &author_id, &destination_id, &views, &avg_rating, &ca);
    if (rc != DB_OK) { free(t); free(g); free(c); free(ca); return false; }

    /* 先拷贝进 QString，再释放 C 缓冲 —— 顺序不能反 */
    if (t) title = QString::fromUtf8(t);
    if (g) tags = QString::fromUtf8(g);
    if (c) content = QString::fromUtf8(c);
    free(t); free(g); free(c); free(ca);
    return true;
}

bool DiaryService::update(int diary_id, int author_id, const QString &title,
                          const QString &tags, const QString &content,
                          const QString &compress_dir)
{
    if (!m_db) return false;
    const QByteArray t = title.toUtf8();
    const QByteArray g = tags.toUtf8();
    const QByteArray c = content.toUtf8();
    const QByteArray d = compress_dir.toUtf8();
    int rc = dbmanager_update_diary(m_db, diary_id, author_id,
                                    t.constData(), g.constData(), c.constData(),
                                    d.constData());
    return rc == DB_OK;
}

bool DiaryService::remove(int diary_id, int author_id)
{
    if (!m_db) return false;
    return dbmanager_delete_diary(m_db, diary_id, author_id) == DB_OK;
}

bool DiaryService::bump_views(int diary_id)
{
    if (!m_db) return false;
    return dbmanager_bump_views(m_db, diary_id) == DB_OK;
}

bool DiaryService::rate(int diary_id, int user_id, int score)
{
    if (!m_db) return false;
    return dbmanager_rate_diary(m_db, diary_id, user_id, score) == DB_OK;
}

/* ======================================================================
 * 以下三个为壳：接口与转换已就绪，算法调用待上游交付后接线。
 * ==================================================================== */

QVector<PathPoint> RouteService::plan_single(int src_vid, int dst_vid,
                                             int strategy, int hour)
{
    /* TODO(W3+): A 交付 sp.h 后接线：
     *   dijkstra_dist/time(&m_graph, src_vid, hour, ...) -> prev[]
     *   path_reconstruct(prev, dst_vid) -> Path
     *   return path_to_points(path, *m_graph, m_meta ? *m_meta : QVector<VertexMeta>{});
     * strategy: 0 距离 / 1 时间 / 2 分层图多交通(A5)。 */
    (void)src_vid; (void)dst_vid; (void)strategy; (void)hour;
    return {};
}

QVector<PathPoint> RouteService::plan_multi(int src_vid, const QVector<int> &targets,
                                            int hour)
{
    /* TODO(W4+): C3 build_distance_matrix + C5 最近邻/2-opt 得 order，
     * tsp_expand_route 合并成一条 Path，再 path_to_points。 */
    (void)src_vid; (void)targets; (void)hour;
    return {};
}

QVector<PlaceItem> FacilityService::nearby(int src_vid, const QString &category,
                                           double radius, int k)
{
    /* TODO(W5): C 实现 nearby.c 后接线：
     *   若 category 非空，先用 B2 倒排索引取候选 cand_vids；
     *   nearby_query(m_graph, src_vid, hour, use_time, cand, n, radius, k, out);
     *   return nearby_to_places(out, returned, m_meta ? *m_meta : {});
     * 注意：必须按路径距离排序，严禁直线距离（红线）。 */
    (void)src_vid; (void)category; (void)radius; (void)k;
    return {};
}

QVector<PlaceItem> RecommendService::top10(int site_id, int user_id, int mode,
                                           const QVector<VertexMeta> &meta)
{
    /* TODO(W5): B 交付 topk.h 后接线：
     *   topk_select(score, id, n, 10, out_id, out_score);
     *   再按 out_id 查顶点详情填 PlaceItem{name, category, score}。
     * mode: 0 热度 / 1 评分 / 2 兴趣（用 users.interest_tags 匹配）。 */
    (void)site_id; (void)user_id; (void)mode; (void)meta;
    return {};
}
