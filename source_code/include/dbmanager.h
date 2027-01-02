/* S4 · 数据访问层：登录校验、日记 CRUD、浏览+1、评分去重、正文压缩落盘。
 * 纯 C + SQLite C API，不依赖 Qt，便于单测；界面层后续包一层 Qt 壳即可复用。
 * 表结构以 data/schema.sql 为准（W1 冻结契约）。 */
#ifndef DBMANAGER_H
#define DBMANAGER_H

#include <stddef.h>

/* C++ 调用方需要 C 链接（dbmanager 是纯 C 库） */
#ifdef __cplusplus
extern "C" {
#endif

/* 数据库句柄（不透明指针，内部持有 sqlite3*） */
typedef struct DbManager DbManager;

/* 登录校验结果：0 成功，<0 失败（区分用户不存在 / 密码错误） */
#define DB_OK                0
#define DB_ERR_OPEN         -1  /* 打开或创建数据库失败 */
#define DB_ERR_SCHEMA       -2  /* 建表失败 */
#define DB_ERR_NO_SUCH_USER -3  /* 用户名不存在 */
#define DB_ERR_BAD_PASSWORD -4  /* 密码不匹配 */
#define DB_ERR_NOMEM        -5  /* 内存分配失败 */
#define DB_ERR_SQL         -6  /* SQL 执行失败 */
#define DB_ERR_NOT_FOUND    -7  /* 记录不存在 */
#define DB_ERR_CONSTRAINT   -8  /* 约束冲突（如重复评分、外键失败） */
#define DB_ERR_INVALID_ARG  -9  /* 参数非法 */

/* 打开（或创建）数据库并保证表结构存在。path 为 .db 文件路径。
 * 成功返回句柄，失败返回 NULL 并把具体错误码写入 *err_out（可为 NULL）。 */
DbManager *dbmanager_open(const char *path, int *err_out);

/* 关闭并释放句柄。允许传 NULL。 */
void dbmanager_close(DbManager *db);

/* 最近一次 SQL 失败的的错误描述（线程内静态缓冲，仅供日志/调试）。 */
const char *dbmanager_last_error(DbManager *db);

/* ---------------- 用户 ---------------- */

/* 按用户名登录：内部用 sha256(salt + ":" + password) 与库中 password_hash 比对。
 * 成功返回 0 并通过 out_user_id 带出用户 id；失败返回对应错误码。
 * password 允许为 NULL/空串（必然失败）。 */
int dbmanager_login(DbManager *db, const char *username, const char *password,
                   int *out_user_id);

/* 注册用户：自动加盐并哈希密码。username 重复返回 DB_ERR_CONSTRAINT。
 * 成功通过 out_user_id 带出新用户 id。interest_tags 可为 NULL。 */
int dbmanager_register_user(DbManager *db, const char *username, const char *password,
                            const char *interest_tags, int *out_user_id);

/* 取用户兴趣标签（逗号分隔原文，调用方 free）。用户不存在返回 DB_ERR_NOT_FOUND。 */
int dbmanager_get_user_tags(DbManager *db, int user_id, char **out_tags);

/* ---------------- 日记 ---------------- */

/* 新建日记：content 经 Huffman 压缩后写入磁盘文件（diaries.compressed_path），
 * 数据库只存压缩文件路径与元数据，不存明文正文。
 * destination_id 允许 <=0 表示无目的地（写 NULL）。
 * 成功通过 out_diary_id 带出新日记 id。 */
int dbmanager_create_diary(DbManager *db, int author_id, const char *title,
                           int destination_id, const char *tags,
                           const char *content, const char *media_paths,
                           const char *compress_dir, int *out_diary_id);

/* 读取日记详情：content 从压缩文件解压还原（调用方 free）。
 * 记录不存在返回 DB_ERR_NOT_FOUND。out_* 字段见实现注释。 */
int dbmanager_get_diary(DbManager *db, int diary_id,
                        char **out_title, char **out_tags, char **out_content,
                        int *out_author_id, int *out_destination_id,
                        int *out_views, double *out_avg_rating,
                        char **out_created_at);

/* 更新日记标题/标签/正文（正文重新压缩落盘）。仅作者可改，否则 DB_ERR_CONSTRAINT。 */
int dbmanager_update_diary(DbManager *db, int diary_id, int author_id,
                           const char *title, const char *tags,
                           const char *content, const char *compress_dir);

/* 删除日记：同时删除压缩文件。仅作者可删。 */
int dbmanager_delete_diary(DbManager *db, int diary_id, int author_id);

/* 浏览量 +1（打开日记即调用）。记录不存在返回 DB_ERR_NOT_FOUND。 */
int dbmanager_bump_views(DbManager *db, int diary_id);

/* 评分（1..5）：同一用户对同一篇日记只计一次，重复评分返回 DB_ERR_CONSTRAINT。
 * 写入后自动重算并更新 diaries.avg_rating。 */
int dbmanager_rate_diary(DbManager *db, int diary_id, int user_id, int score);

/* 按标题精确查询（配合 B 的名称索引/全文检索）。命中返回 0 并带出 id，
 * 未命中返回 DB_ERR_NOT_FOUND。title 区分大小写由 SQLite 默认行为决定。 */
int dbmanager_find_by_title(DbManager *db, const char *title, int *out_diary_id);

/* 按目的地列出日记 id（升序），调用方 free *out_ids；*out_count 置 0 表示无记录。 */
int dbmanager_list_by_destination(DbManager *db, int destination_id,
                                 int **out_ids, int *out_count);

/* ---------------- 景区（供主框架下拉与状态栏） ---------------- */

/* 列出全部景区（按 id 升序）。*out_ids 与 *out_names 均为 malloc 数组（长度
 * *out_count）；调用方需逐项 free(out_names[i]) 后再 free 两个数组。
 * 无记录时 *out_count 置 0。 */
int dbmanager_list_sites(DbManager *db, int **out_ids, char ***out_names, int *out_count);

/* 取某景区的图规模（顶点数 / 有向边数），供状态栏显示「n 顶点 / m 边」。
 * 景区不存在返回 DB_ERR_NOT_FOUND。 */
int dbmanager_site_graph_size(DbManager *db, int site_id,
                             int *out_n_vertices, int *out_n_edges);

/* 列出全部用户名（按 id 升序），供主框架用户下拉。*out_names 为 malloc 数组
 * （长度 *out_count），调用方逐项 free(out_names[i]) 后再 free 数组。 */
int dbmanager_list_users(DbManager *db, char ***out_names, int *out_count);

#ifdef __cplusplus
}
#endif

#endif /* DBMANAGER_H */
