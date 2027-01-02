/*
 * import_to_sqlite.c —— B9 初始数据批量导入工具（纯 C + cJSON + SQLite3 C API）
 * 任务书：B-哈希-检索-TopK.md §B9
 * commit: feat(import): cJSON 批量导入与三道校验
 *
 * 功能：
 *   1) 读取 data/raw/site_*.json（200 个景区/校园），按 data/schema.sql 的列
 *      插入 sites / vertices / edges；
 *   2) 读取 data/seed/users.json -> users，data/seed/diaries.json ->
 *      diaries + diary_ratings；
 *   3) 三道校验（不合格行打印 文件:行号 并跳过，不炸整库）：
 *        a. 边端点 from_v/to_v 必须存在于同 site 的有效顶点里（防悬空边）；
 *        b. length > 0、ideal_speed > 0、modes ∈ [1,7]，顶点坐标/类型合法；
 *        c. 同表唯一键不重复：顶点 id、边 id、边 (from_v,to_v)、用户名、
 *           日记 id、评分 (diary_id,user_id)；重复行告警跳过，同时 SQL 用
 *           INSERT OR REPLACE 保证重复导入幂等；
 *   4) 每个文件（每个 site / users.json / diaries.json）各自包在一个事务里，
 *      中途 SQL 失败 ROLLBACK，成功后 COMMIT。
 *
 * 主键映射（与 data/schema.sql 注释一致）：
 *   vertices.id      = site_id * 1000000 + JSON vertices[].id（全局唯一主键）
 *   vertices.local_vid = JSON vertices[].id（0..n-1 局部编号）
 *   edges.id         = site_id * 1000000 + JSON edges[].id（全局唯一主键）
 *   edges.from_v/to_v 引用 vertices.local_vid（同 site 内）
 *
 * 编译（依赖 cJSON 与 SQLite amalgamation，均为单文件公开源码）：
 *   gcc -std=c11 -O2 -I<sqlite_dir> -I<cjson_dir> \
 *       source_code/src/data_import/import_to_sqlite.c <cjson_dir>/cJSON.c \
 *       <sqlite_dir>/sqlite3.c -o build/import_to_sqlite.exe -lm
 *
 * 用法：
 *   import_to_sqlite [db_path] [raw_dir] [seed_dir] [schema_file]
 * 默认：data/travel.db  data/raw  data/seed  （schema_file 可选；给了就先建表）
 */
#include "cJSON.h"
#include "sqlite3.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

#define ID_STRIDE 1000000LL
#define MAX_SITE_ID 2000

typedef struct {
    int sites;
    int vertices;
    int edges;
    int users;
    int diaries;
    int ratings;
    int skipped_rows;
    int failed_files;
} ImportStats;

/* ---------------- 基础工具 ---------------- */

static char *read_text_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = '\0';
    return buf;
}

static int file_exists(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (fp != NULL) {
        fclose(fp);
        return 1;
    }
    return 0;
}

static void warn_row(const char *file, int line, const char *msg)
{
    if (line > 0) {
        printf("[WARN] %s:%d: %s\n", file, line, msg);
    } else {
        printf("[WARN] %s: %s\n", file, msg);
    }
}

static int jget_int(const cJSON *obj, const char *key, int *out)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsNumber(it)) {
        return 0;
    }
    double v = it->valuedouble;
    if (v != (double)(long long)v || v < (double)INT_MIN || v > (double)INT_MAX) {
        return 0;
    }
    *out = (int)v;
    return 1;
}

static int jget_num(const cJSON *obj, const char *key, double *out)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsNumber(it) || !isfinite(it->valuedouble)) {
        return 0;
    }
    *out = it->valuedouble;
    return 1;
}

/* 返回字符串字段值；字段不存在或不是字符串返回 NULL */
static const char *jget_str(const cJSON *obj, const char *key)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsString(it) || it->valuestring == NULL) {
        return NULL;
    }
    return it->valuestring;
}

/* ---------------- JSON 条目行号定位（用于 文件:行号 告警） ---------------- */

/* lb 指向顶层数组的 '['；返回第 idx 个对象元素的起始行号（从 1 计），失败返回 -1 */
static int bracket_item_line(const char *text, const char *lb, int idx)
{
    int line = 1;
    for (const char *q = text; q < lb; ++q) {
        if (*q == '\n') {
            line++;
        }
    }
    int bd = 0;      /* [ ] 深度 */
    int brd = 0;     /* { } 深度 */
    int count = 0;
    int in_str = 0;
    int esc = 0;

    for (const char *p = lb; *p != '\0'; ++p) {
        char c = *p;
        if (c == '\n') {
            ++line;
            continue;
        }
        if (in_str) {
            if (esc) {
                esc = 0;
            } else if (c == '\\') {
                esc = 1;
            } else if (c == '"') {
                in_str = 0;
            }
            continue;
        }
        if (c == '"') {
            in_str = 1;
            continue;
        }
        if (c == '[') {
            ++bd;
            continue;
        }
        if (c == ']') {
            --bd;
            if (bd == 0) {
                break;
            }
            continue;
        }
        if (c == '{') {
            if (bd == 1 && brd == 0) {
                if (count == idx) {
                    return line;
                }
                ++count;
            }
            ++brd;
        } else if (c == '}') {
            --brd;
        }
    }
    return -1;
}

/* 顶层是数组的 JSON 文件（users.json / diaries.json） */
static int top_array_line(const char *text, int idx)
{
    const char *lb = strchr(text, '[');
    if (lb == NULL) {
        return -1;
    }
    return bracket_item_line(text, lb, idx);
}

/* 顶层对象里的数组字段（site json 的 vertices / edges） */
static int section_item_line(const char *text, const char *key, int idx)
{
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *k = strstr(text, pat);
    if (k == NULL) {
        return -1;
    }
    const char *lb = strchr(k, '[');
    if (lb == NULL) {
        return -1;
    }
    return bracket_item_line(text, lb, idx);
}

/* ---------------- 小集合工具（线性即可，单文件规模 <= 数百） ---------------- */

static int int_contains(const int *arr, int n, int v)
{
    for (int i = 0; i < n; ++i) {
        if (arr[i] == v) {
            return 1;
        }
    }
    return 0;
}

static void reset_stmt(sqlite3_stmt *st)
{
    sqlite3_reset(st);
    sqlite3_clear_bindings(st);
}

/* ---------------- 导入单个 site json ---------------- */

static int import_site_file(sqlite3 *db, const char *path, ImportStats *st)
{
    char *text = read_text_file(path);
    if (text == NULL) {
        warn_row(path, 0, "无法读取文件，跳过");
        st->failed_files++;
        return -1;
    }
    cJSON *root = cJSON_Parse(text);
    if (root == NULL || !cJSON_IsObject(root)) {
        warn_row(path, 1, "JSON 解析失败或顶层不是对象，跳过整个文件");
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    int site_id = -1;
    const char *sname = jget_str(root, "name");
    const char *kind = jget_str(root, "kind");
    const char *city = jget_str(root, "city");
    if (!jget_int(root, "site_id", &site_id) || site_id < 0 || site_id >= MAX_SITE_ID) {
        warn_row(path, 1, "site_id 非法，跳过整个文件");
        goto fail_file;
    }
    if (sname == NULL || sname[0] == '\0' || kind == NULL ||
        (strcmp(kind, "campus") != 0 && strcmp(kind, "scenic") != 0)) {
        warn_row(path, 1, "name/kind 非法，跳过整个文件");
        goto fail_file;
    }
    if (city == NULL) {
        city = "";
    }

    long long base = (long long)site_id * ID_STRIDE;

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL) != SQLITE_OK) {
        warn_row(path, 0, "BEGIN 事务失败，跳过整个文件");
        goto fail_file;
    }

    sqlite3_stmt *st_del_e = NULL, *st_del_v = NULL, *st_site = NULL, *st_vert = NULL, *st_edge = NULL;
    int rc = SQLITE_OK;
    rc = sqlite3_prepare_v2(db, "DELETE FROM edges WHERE site_id=?", -1, &st_del_e, NULL);
    if (rc == SQLITE_OK) rc = sqlite3_prepare_v2(db, "DELETE FROM vertices WHERE site_id=?", -1, &st_del_v, NULL);
    if (rc == SQLITE_OK) {
        rc = sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO sites (id, name, kind, city) VALUES (?,?,?,?)",
            -1, &st_site, NULL);
    }
    if (rc == SQLITE_OK) {
        rc = sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO vertices (id, site_id, local_vid, name, vtype, category, x, y) "
            "VALUES (?,?,?,?,?,?,?,?)", -1, &st_vert, NULL);
    }
    if (rc == SQLITE_OK) {
        rc = sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO edges (id, site_id, from_v, to_v, length, ideal_speed, modes, road_type) "
            "VALUES (?,?,?,?,?,?,?,?)", -1, &st_edge, NULL);
    }
    if (rc != SQLITE_OK) {
        warn_row(path, 0, "预编译 SQL 失败，回滚");
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        goto cleanup_stmts;
    }

    /* 幂等：先清掉该 site 旧的边与顶点（先边后点，避免外键顺序问题） */
    sqlite3_bind_int(st_del_e, 1, site_id);
    sqlite3_step(st_del_e);
    reset_stmt(st_del_e);
    sqlite3_bind_int(st_del_v, 1, site_id);
    sqlite3_step(st_del_v);
    reset_stmt(st_del_v);

    sqlite3_bind_int(st_site, 1, site_id);
    sqlite3_bind_text(st_site, 2, sname, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_site, 3, kind, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st_site, 4, city, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st_site) != SQLITE_DONE) {
        warn_row(path, 0, "写入 sites 失败，回滚整个文件");
        reset_stmt(st_site);
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        goto cleanup_stmts;
    }
    reset_stmt(st_site);

    /* ---- 顶点：校验后插入，记录有效 local_vid 供边端点校验 ---- */
    const cJSON *verts = cJSON_GetObjectItemCaseSensitive(root, "vertices");
    int nv = cJSON_IsArray(verts) ? cJSON_GetArraySize(verts) : 0;
    int *valid_vids = (int *)malloc((size_t)(nv > 0 ? nv : 1) * sizeof(int));
    int nvalid = 0;
    if (valid_vids == NULL) {
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        goto cleanup_stmts;
    }

    for (int i = 0; i < nv; ++i) {
        const cJSON *v = cJSON_GetArrayItem(verts, i);
        int line = section_item_line(text, "vertices", i);
        char msg[256];
        if (!cJSON_IsObject(v)) {
            warn_row(path, line, "vertices 条目不是对象，跳过");
            st->skipped_rows++;
            continue;
        }
        int vid = -1, vtype = -1;
        double x = 0.0, y = 0.0;
        const char *vname = jget_str(v, "name");
        const char *vcat = jget_str(v, "category");
        if (!jget_int(v, "id", &vid) || vid < 0 || vid >= ID_STRIDE) {
            snprintf(msg, sizeof(msg), "顶点[%d] id 缺失或越界，跳过", i);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (vname == NULL || vname[0] == '\0') {
            snprintf(msg, sizeof(msg), "顶点 id=%d 缺少 name，跳过", vid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!jget_int(v, "vtype", &vtype) || vtype < 0 || vtype > 3) {
            snprintf(msg, sizeof(msg), "顶点 id=%d vtype 非法（须为 0..3），跳过", vid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!jget_num(v, "x", &x) || !jget_num(v, "y", &y)) {
            snprintf(msg, sizeof(msg), "顶点 id=%d 坐标 x/y 非法，跳过", vid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (vcat == NULL) {
            vcat = "";
        }
        if (int_contains(valid_vids, nvalid, vid)) {
            snprintf(msg, sizeof(msg), "顶点 id=%d 在本文件重复，跳过重复行", vid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }

        long long gid = base + vid;
        sqlite3_bind_int64(st_vert, 1, gid);
        sqlite3_bind_int(st_vert, 2, site_id);
        sqlite3_bind_int(st_vert, 3, vid);
        sqlite3_bind_text(st_vert, 4, vname, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(st_vert, 5, vtype);
        sqlite3_bind_text(st_vert, 6, vcat, -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(st_vert, 7, x);
        sqlite3_bind_double(st_vert, 8, y);
        if (sqlite3_step(st_vert) != SQLITE_DONE) {
            snprintf(msg, sizeof(msg), "写入顶点 id=%d 失败: %s，跳过", vid, sqlite3_errmsg(db));
            warn_row(path, line, msg);
            st->skipped_rows++;
        } else {
            valid_vids[nvalid++] = vid;
            st->vertices++;
        }
        reset_stmt(st_vert);
    }

    /* ---- 边：三道校验 ---- */
    const cJSON *edges = cJSON_GetObjectItemCaseSensitive(root, "edges");
    int ne = cJSON_IsArray(edges) ? cJSON_GetArraySize(edges) : 0;
    int cap_e = (ne > 0) ? ne : 1;
    int *seen_eids = (int *)malloc((size_t)cap_e * sizeof(int));
    int *seen_from = (int *)malloc((size_t)cap_e * sizeof(int));
    int *seen_to = (int *)malloc((size_t)cap_e * sizeof(int));
    int *seen_modes = (int *)malloc((size_t)cap_e * sizeof(int));
    int nseen = 0;
    if (seen_eids == NULL || seen_from == NULL || seen_to == NULL || seen_modes == NULL) {
        warn_row(path, 0, "内存不足，回滚");
        free(seen_eids);
        free(seen_from);
        free(seen_to);
        free(seen_modes);
        free(valid_vids);
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        goto cleanup_stmts;
    }

    for (int i = 0; i < ne; ++i) {
        const cJSON *e = cJSON_GetArrayItem(edges, i);
        int line = section_item_line(text, "edges", i);
        char msg[320];
        if (!cJSON_IsObject(e)) {
            warn_row(path, line, "edges 条目不是对象，跳过");
            st->skipped_rows++;
            continue;
        }
        int eid = -1, from_v = -1, to_v = -1, modes = -1;
        double length = 0.0, speed = 0.0;
        if (!jget_int(e, "id", &eid) || eid < 0 || eid >= ID_STRIDE) {
            snprintf(msg, sizeof(msg), "边[%d] id 缺失或越界，跳过", i);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!jget_int(e, "from_v", &from_v) || !jget_int(e, "to_v", &to_v)) {
            snprintf(msg, sizeof(msg), "边 id=%d 缺少 from_v/to_v，跳过", eid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        /* 校验 1：边端点必须存在 */
        if (!int_contains(valid_vids, nvalid, from_v) || !int_contains(valid_vids, nvalid, to_v)) {
            snprintf(msg, sizeof(msg),
                     "边 id=%d 端点不存在（from_v=%d, to_v=%d），校验失败跳过", eid, from_v, to_v);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        /* 校验 2：正权与模式合法 */
        if (!jget_num(e, "length", &length) || !(length > 0.0)) {
            snprintf(msg, sizeof(msg), "边 id=%d length=%.3f 非法（须 >0），校验失败跳过", eid, length);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!jget_num(e, "ideal_speed", &speed) || !(speed > 0.0)) {
            snprintf(msg, sizeof(msg), "边 id=%d ideal_speed 非法（须 >0），校验失败跳过", eid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!jget_int(e, "modes", &modes) || modes < 1 || modes > 7) {
            snprintf(msg, sizeof(msg), "边 id=%d modes 非法（须为 1..7 位掩码），跳过", eid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        /* 校验 3：同表唯一键不重复。
           edges 的主键是 id；同一 (from_v,to_v) 允许并行多条边（步行/自行车/电瓶车
           分属不同道路层，modes 不同），只有 (from_v,to_v,modes) 完全相同才判重复。 */
        if (int_contains(seen_eids, nseen, eid)) {
            snprintf(msg, sizeof(msg), "边 id=%d 在本文件重复，跳过重复行", eid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        int dup_edge = 0;
        for (int k = 0; k < nseen; ++k) {
            if (seen_from[k] == from_v && seen_to[k] == to_v && seen_modes[k] == modes) {
                dup_edge = 1;
                break;
            }
        }
        if (dup_edge) {
            snprintf(msg, sizeof(msg),
                     "重复有向边 (%d -> %d, modes=%d)，边 id=%d 跳过", from_v, to_v, modes, eid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }

        const char *road_type = jget_str(e, "road_type");
        if (road_type == NULL) {
            road_type = "walk";
        }

        long long gid = base + eid;
        sqlite3_bind_int64(st_edge, 1, gid);
        sqlite3_bind_int(st_edge, 2, site_id);
        sqlite3_bind_int(st_edge, 3, from_v);
        sqlite3_bind_int(st_edge, 4, to_v);
        sqlite3_bind_double(st_edge, 5, length);
        sqlite3_bind_double(st_edge, 6, speed);
        sqlite3_bind_int(st_edge, 7, modes);
        sqlite3_bind_text(st_edge, 8, road_type, -1, SQLITE_TRANSIENT);
        if (sqlite3_step(st_edge) != SQLITE_DONE) {
            snprintf(msg, sizeof(msg), "写入边 id=%d 失败: %s，跳过", eid, sqlite3_errmsg(db));
            warn_row(path, line, msg);
            st->skipped_rows++;
        } else {
            seen_eids[nseen] = eid;
            seen_from[nseen] = from_v;
            seen_to[nseen] = to_v;
            seen_modes[nseen] = modes;
            ++nseen;
            st->edges++;
        }
        reset_stmt(st_edge);
    }

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        warn_row(path, 0, "COMMIT 失败，回滚整个文件");
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        free(seen_eids);
        free(seen_from);
        free(seen_to);
        free(seen_modes);
        free(valid_vids);
        goto cleanup_stmts;
    }

    st->sites++;
    free(seen_eids);
    free(seen_from);
    free(seen_to);
    free(seen_modes);
    free(valid_vids);

cleanup_stmts:
    sqlite3_finalize(st_del_e);
    sqlite3_finalize(st_del_v);
    sqlite3_finalize(st_site);
    sqlite3_finalize(st_vert);
    sqlite3_finalize(st_edge);

fail_file:
    cJSON_Delete(root);
    free(text);
    return 0;
}

/* ---------------- users.json ---------------- */

static int import_users_file(sqlite3 *db, const char *path, ImportStats *st)
{
    char *text = read_text_file(path);
    if (text == NULL) {
        warn_row(path, 0, "无法读取文件，跳过");
        st->failed_files++;
        return -1;
    }
    cJSON *root = cJSON_Parse(text);
    if (root == NULL || !cJSON_IsArray(root)) {
        warn_row(path, 1, "JSON 解析失败或顶层不是数组，跳过整个文件");
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL) != SQLITE_OK) {
        warn_row(path, 0, "BEGIN 事务失败");
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    sqlite3_stmt *ins = NULL;
    if (sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO users (id, username, password_hash, salt, interest_tags, created_at) "
            "VALUES (?,?,?,?,?, COALESCE(?, datetime('now')))", -1, &ins, NULL) != SQLITE_OK) {
        warn_row(path, 0, "预编译 users INSERT 失败，回滚");
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    int n = cJSON_GetArraySize(root);
    const char **seen_names = (const char **)malloc((size_t)(n > 0 ? n : 1) * sizeof(char *));
    int nseen = 0;

    for (int i = 0; i < n; ++i) {
        const cJSON *u = cJSON_GetArrayItem(root, i);
        int line = top_array_line(text, i);
        char msg[256];
        if (!cJSON_IsObject(u)) {
            warn_row(path, line, "users 条目不是对象，跳过");
            st->skipped_rows++;
            continue;
        }
        int uid = -1;
        const char *username = jget_str(u, "username");
        const char *phash = jget_str(u, "password_hash");
        const char *salt = jget_str(u, "salt");
        const char *tags = jget_str(u, "interest_tags");
        const char *created = jget_str(u, "created_at");
        if (!jget_int(u, "id", &uid) || uid < 0) {
            snprintf(msg, sizeof(msg), "用户[%d] id 非法，跳过", i);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (username == NULL || username[0] == '\0' || phash == NULL || phash[0] == '\0' || salt == NULL) {
            snprintf(msg, sizeof(msg), "用户 id=%d 缺少 username/password_hash/salt，跳过", uid);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        int dup = 0;
        for (int k = 0; k < nseen; ++k) {
            if (strcmp(seen_names[k], username) == 0) {
                dup = 1;
                break;
            }
        }
        if (dup) {
            snprintf(msg, sizeof(msg), "用户名 %s 重复，跳过", username);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (tags == NULL) {
            tags = "";
        }

        sqlite3_bind_int(ins, 1, uid);
        sqlite3_bind_text(ins, 2, username, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 3, phash, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 4, salt, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins, 5, tags, -1, SQLITE_TRANSIENT);
        if (created != NULL) {
            sqlite3_bind_text(ins, 6, created, -1, SQLITE_TRANSIENT);
        } else {
            sqlite3_bind_null(ins, 6);
        }
        if (sqlite3_step(ins) != SQLITE_DONE) {
            snprintf(msg, sizeof(msg), "写入用户 id=%d 失败: %s，跳过", uid, sqlite3_errmsg(db));
            warn_row(path, line, msg);
            st->skipped_rows++;
        } else {
            seen_names[nseen++] = username;
            st->users++;
        }
        reset_stmt(ins);
    }

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        warn_row(path, 0, "COMMIT 失败，回滚整个 users.json");
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
    }
    sqlite3_finalize(ins);
    free(seen_names);
    cJSON_Delete(root);
    free(text);
    return 0;
}

/* ---------------- diaries.json ---------------- */

typedef struct {
    sqlite3 *db;
    sqlite3_stmt *user_exists;
    sqlite3_stmt *site_exists;
    sqlite3_stmt *del_ratings;
    sqlite3_stmt *ins_rating;
} DiaryStmts;

static int row_exists(sqlite3_stmt *st, int id)
{
    int found = 0;
    sqlite3_bind_int(st, 1, id);
    if (sqlite3_step(st) == SQLITE_ROW) {
        found = 1;
    }
    reset_stmt(st);
    return found;
}

static int import_diaries_file(sqlite3 *db, const char *path, ImportStats *st)
{
    char *text = read_text_file(path);
    if (text == NULL) {
        warn_row(path, 0, "无法读取文件，跳过");
        st->failed_files++;
        return -1;
    }
    cJSON *root = cJSON_Parse(text);
    if (root == NULL || !cJSON_IsArray(root)) {
        warn_row(path, 1, "JSON 解析失败或顶层不是数组，跳过整个文件");
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    if (sqlite3_exec(db, "BEGIN IMMEDIATE;", NULL, NULL, NULL) != SQLITE_OK) {
        warn_row(path, 0, "BEGIN 事务失败");
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    DiaryStmts ds;
    memset(&ds, 0, sizeof(ds));
    ds.db = db;
    sqlite3_stmt *ins_diary = NULL;
    int prep_ok = 1;
    if (sqlite3_prepare_v2(db, "SELECT 1 FROM users WHERE id=?", -1, &ds.user_exists, NULL) != SQLITE_OK) prep_ok = 0;
    if (prep_ok && sqlite3_prepare_v2(db, "SELECT 1 FROM sites WHERE id=?", -1, &ds.site_exists, NULL) != SQLITE_OK) prep_ok = 0;
    if (prep_ok && sqlite3_prepare_v2(db, "DELETE FROM diary_ratings WHERE diary_id=?", -1, &ds.del_ratings, NULL) != SQLITE_OK) prep_ok = 0;
    if (prep_ok && sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO diary_ratings (diary_id, user_id, score) VALUES (?,?,?)",
            -1, &ds.ins_rating, NULL) != SQLITE_OK) prep_ok = 0;
    if (prep_ok && sqlite3_prepare_v2(db,
            "INSERT OR REPLACE INTO diaries (id, author_id, title, destination_id, tags, content, "
            "media_paths, views, avg_rating, compressed_path, created_at) "
            "VALUES (?,?,?,?,?,?,?,?,?,?, COALESCE(?, datetime('now')))",
            -1, &ins_diary, NULL) != SQLITE_OK) prep_ok = 0;
    if (!prep_ok) {
        warn_row(path, 0, "预编译 SQL 失败，回滚");
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        sqlite3_finalize(ds.user_exists);
        sqlite3_finalize(ds.site_exists);
        sqlite3_finalize(ds.del_ratings);
        sqlite3_finalize(ds.ins_rating);
        sqlite3_finalize(ins_diary);
        cJSON_Delete(root);
        free(text);
        st->failed_files++;
        return -1;
    }

    int n = cJSON_GetArraySize(root);
    for (int i = 0; i < n; ++i) {
        const cJSON *d = cJSON_GetArrayItem(root, i);
        int line = top_array_line(text, i);
        char msg[320];
        if (!cJSON_IsObject(d)) {
            warn_row(path, line, "diaries 条目不是对象，跳过");
            st->skipped_rows++;
            continue;
        }
        int did = -1, author = -1, dest = -1, has_dest = 0, views = 0;
        double avg_rating = 0.0;
        const char *title = jget_str(d, "title");
        const char *tags = jget_str(d, "tags");
        const char *content = jget_str(d, "content");
        const char *media = jget_str(d, "media_paths");
        const char *cpath = jget_str(d, "compressed_path");
        const char *created = jget_str(d, "created_at");

        if (!jget_int(d, "id", &did) || did < 0) {
            snprintf(msg, sizeof(msg), "日记[%d] id 非法，跳过", i);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!jget_int(d, "author_id", &author) || author < 0) {
            snprintf(msg, sizeof(msg), "日记 id=%d 缺少 author_id，跳过", did);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (!row_exists(ds.user_exists, author)) {
            snprintf(msg, sizeof(msg), "日记 id=%d 作者 user_id=%d 不存在，跳过", did, author);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        if (title == NULL || title[0] == '\0' || content == NULL) {
            snprintf(msg, sizeof(msg), "日记 id=%d 缺少 title/content，跳过", did);
            warn_row(path, line, msg);
            st->skipped_rows++;
            continue;
        }
        /* destination_id 可为空；存在时必须是已入库的 site */
        const cJSON *dj = cJSON_GetObjectItemCaseSensitive(d, "destination_id");
        if (cJSON_IsNumber(dj)) {
            if (!jget_int(d, "destination_id", &dest)) {
                snprintf(msg, sizeof(msg), "日记 id=%d destination_id 非法，跳过", did);
                warn_row(path, line, msg);
                st->skipped_rows++;
                continue;
            }
            if (!row_exists(ds.site_exists, dest)) {
                snprintf(msg, sizeof(msg), "日记 id=%d destination_id=%d 不存在，跳过", did, dest);
                warn_row(path, line, msg);
                st->skipped_rows++;
                continue;
            }
            has_dest = 1;
        }
        if (jget_int(d, "views", &views) == 0) {
            views = 0;
        }
        if (views < 0) {
            views = 0;
        }
        if (jget_num(d, "avg_rating", &avg_rating) == 0) {
            avg_rating = 0.0;
        }
        if (tags == NULL) tags = "";
        if (media == NULL) media = "";
        if (cpath == NULL) cpath = "";

        sqlite3_bind_int(ins_diary, 1, did);
        sqlite3_bind_int(ins_diary, 2, author);
        sqlite3_bind_text(ins_diary, 3, title, -1, SQLITE_TRANSIENT);
        if (has_dest) {
            sqlite3_bind_int(ins_diary, 4, dest);
        } else {
            sqlite3_bind_null(ins_diary, 4);
        }
        sqlite3_bind_text(ins_diary, 5, tags, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins_diary, 6, content, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(ins_diary, 7, media, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(ins_diary, 8, views);
        sqlite3_bind_double(ins_diary, 9, avg_rating);
        sqlite3_bind_text(ins_diary, 10, cpath, -1, SQLITE_TRANSIENT);
        if (created != NULL) {
            sqlite3_bind_text(ins_diary, 11, created, -1, SQLITE_TRANSIENT);
        } else {
            sqlite3_bind_null(ins_diary, 11);
        }
        if (sqlite3_step(ins_diary) != SQLITE_DONE) {
            snprintf(msg, sizeof(msg), "写入日记 id=%d 失败: %s，跳过", did, sqlite3_errmsg(db));
            warn_row(path, line, msg);
            st->skipped_rows++;
            reset_stmt(ins_diary);
            continue;
        }
        reset_stmt(ins_diary);
        st->diaries++;

        /* 覆盖该日记的旧评分，再插入新评分（按 (diary_id,user_id) 去重） */
        sqlite3_bind_int(ds.del_ratings, 1, did);
        sqlite3_step(ds.del_ratings);
        reset_stmt(ds.del_ratings);

        const cJSON *ratings = cJSON_GetObjectItemCaseSensitive(d, "ratings");
        if (cJSON_IsArray(ratings)) {
            int nr = cJSON_GetArraySize(ratings);
            int seen_users[128];
            int nsu = 0;
            for (int r = 0; r < nr; ++r) {
                const cJSON *rt = cJSON_GetArrayItem(ratings, r);
                int ruser = -1, score = -1;
                if (!cJSON_IsObject(rt) || !jget_int(rt, "user_id", &ruser) ||
                    !jget_int(rt, "score", &score) || ruser < 0 || score < 1 || score > 5) {
                    snprintf(msg, sizeof(msg), "日记 id=%d 的第 %d 条评分非法，跳过", did, r);
                    warn_row(path, line, msg);
                    st->skipped_rows++;
                    continue;
                }
                if (!row_exists(ds.user_exists, ruser)) {
                    snprintf(msg, sizeof(msg), "日记 id=%d 评分 user_id=%d 不存在，跳过", did, ruser);
                    warn_row(path, line, msg);
                    st->skipped_rows++;
                    continue;
                }
                if (int_contains(seen_users, nsu, ruser)) {
                    snprintf(msg, sizeof(msg), "日记 id=%d 评分 user_id=%d 重复，跳过", did, ruser);
                    warn_row(path, line, msg);
                    st->skipped_rows++;
                    continue;
                }
                sqlite3_bind_int(ds.ins_rating, 1, did);
                sqlite3_bind_int(ds.ins_rating, 2, ruser);
                sqlite3_bind_int(ds.ins_rating, 3, score);
                if (sqlite3_step(ds.ins_rating) != SQLITE_DONE) {
                    snprintf(msg, sizeof(msg), "写入评分失败: %s，跳过", sqlite3_errmsg(db));
                    warn_row(path, line, msg);
                    st->skipped_rows++;
                } else {
                    seen_users[nsu++] = ruser;
                    st->ratings++;
                }
                reset_stmt(ds.ins_rating);
            }
        }
    }

    if (sqlite3_exec(db, "COMMIT;", NULL, NULL, NULL) != SQLITE_OK) {
        warn_row(path, 0, "COMMIT 失败，回滚整个 diaries.json");
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
    }

    sqlite3_finalize(ds.user_exists);
    sqlite3_finalize(ds.site_exists);
    sqlite3_finalize(ds.del_ratings);
    sqlite3_finalize(ds.ins_rating);
    sqlite3_finalize(ins_diary);
    cJSON_Delete(root);
    free(text);
    return 0;
}

/* ---------------- 目录枚举 data/raw/site_*.json ---------------- */

static int cmp_str_ptr(const void *a, const void *b)
{
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void free_str_list(char **arr, int n)
{
    for (int i = 0; i < n; ++i) {
        free(arr[i]);
    }
    free(arr);
}

static int push_str(char ***arr, int *n, int *cap, const char *s)
{
    if (*n == *cap) {
        int nc = (*cap > 0) ? (*cap * 2) : 64;
        char **na = (char **)realloc(*arr, (size_t)nc * sizeof(char *));
        if (na == NULL) {
            return -1;
        }
        *arr = na;
        *cap = nc;
    }
    char *copy = (char *)malloc(strlen(s) + 1);
    if (copy == NULL) {
        return -1;
    }
    strcpy(copy, s);
    (*arr)[(*n)++] = copy;
    return 0;
}

static int list_site_files(const char *dir, char ***out_paths, int *out_n)
{
    char **files = NULL;
    int n = 0, cap = 0;

#ifdef _WIN32
    char pattern[1024];
    snprintf(pattern, sizeof(pattern), "%s/site_*.json", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        *out_paths = NULL;
        *out_n = 0;
        return 0;
    }
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            char full[1024];
            snprintf(full, sizeof(full), "%s/%s", dir, fd.cFileName);
            if (push_str(&files, &n, &cap, full) != 0) {
                break;
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    if (d == NULL) {
        *out_paths = NULL;
        *out_n = 0;
        return 0;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        size_t len = strlen(name);
        if (strncmp(name, "site_", 5) == 0 && len > 5 &&
            strcmp(name + len - 5, ".json") == 0) {
            char full[1024];
            snprintf(full, sizeof(full), "%s/%s", dir, name);
            if (push_str(&files, &n, &cap, full) != 0) {
                break;
            }
        }
    }
    closedir(d);
#endif

    if (n > 1) {
        qsort(files, (size_t)n, sizeof(char *), cmp_str_ptr);
    }
    *out_paths = files;
    *out_n = n;
    return 0;
}

/* ---------------- 建表 + 主流程 ---------------- */

static int apply_schema_file(sqlite3 *db, const char *path)
{
    char *sql = read_text_file(path);
    if (sql == NULL) {
        fprintf(stderr, "[ERROR] 无法读取 schema 文件: %s\n", path);
        return -1;
    }
    char *err = NULL;
    int rc = sqlite3_exec(db, sql, NULL, NULL, &err);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "[ERROR] 执行 schema 失败: %s\n", err != NULL ? err : "unknown");
        sqlite3_free(err);
    }
    free(sql);
    return (rc == SQLITE_OK) ? 0 : -1;
}

static void print_table_counts(sqlite3 *db)
{
    static const char *tables[] = {
        "sites", "vertices", "edges", "users", "diaries", "diary_ratings"
    };
    printf("[import] 数据库统计：");
    for (int i = 0; i < 6; ++i) {
        char sql[96];
        snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM %s", tables[i]);
        sqlite3_stmt *st = NULL;
        int cnt = -1;
        if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK &&
            sqlite3_step(st) == SQLITE_ROW) {
            cnt = sqlite3_column_int(st, 0);
        }
        sqlite3_finalize(st);
        printf(" %s=%d", tables[i], cnt);
    }
    printf("\n");
}

static void print_usage(const char *prog)
{
    printf("用法: %s [db_path] [raw_dir] [seed_dir] [schema_file]\n", prog);
    printf("  默认: db_path=data/travel.db  raw_dir=data/raw  seed_dir=data/seed\n");
    printf("  schema_file 可选：给出则先执行建表 SQL（如 data/schema.sql）\n");
    printf("  示例: %s data/travel.db data/raw data/seed data/schema.sql\n", prog);
}

int main(int argc, char **argv)
{
    if (argc >= 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        print_usage(argv[0]);
        return 0;
    }

    const char *db_path = (argc > 1) ? argv[1] : "data/travel.db";
    const char *raw_dir = (argc > 2) ? argv[2] : "data/raw";
    const char *seed_dir = (argc > 3) ? argv[3] : "data/seed";
    const char *schema_path = (argc > 4) ? argv[4] : NULL;

    sqlite3 *db = NULL;
    if (sqlite3_open(db_path, &db) != SQLITE_OK) {
        fprintf(stderr, "[ERROR] 无法打开数据库 %s: %s\n", db_path,
                db != NULL ? sqlite3_errmsg(db) : "open failed");
        sqlite3_close(db);
        return 1;
    }
    sqlite3_exec(db, "PRAGMA foreign_keys = ON;", NULL, NULL, NULL);

    if (schema_path != NULL && schema_path[0] != '\0') {
        if (apply_schema_file(db, schema_path) != 0) {
            sqlite3_close(db);
            return 1;
        }
    }

    ImportStats stats;
    memset(&stats, 0, sizeof(stats));

    char **files = NULL;
    int nfiles = 0;
    list_site_files(raw_dir, &files, &nfiles);
    if (nfiles == 0) {
        fprintf(stderr, "[ERROR] 在 %s 下没有找到 site_*.json\n", raw_dir);
        sqlite3_close(db);
        return 1;
    }
    printf("[import] 发现 %d 个 site 文件，开始导入（每文件一个事务）...\n", nfiles);
    for (int i = 0; i < nfiles; ++i) {
        import_site_file(db, files[i], &stats);
    }
    free_str_list(files, nfiles);

    char path_buf[1024];
    snprintf(path_buf, sizeof(path_buf), "%s/users.json", seed_dir);
    if (file_exists(path_buf)) {
        import_users_file(db, path_buf, &stats);
    } else {
        printf("[import] 未找到 %s，跳过用户导入\n", path_buf);
    }
    snprintf(path_buf, sizeof(path_buf), "%s/diaries.json", seed_dir);
    if (file_exists(path_buf)) {
        import_diaries_file(db, path_buf, &stats);
    } else {
        printf("[import] 未找到 %s，跳过日记导入\n", path_buf);
    }

    printf("[import] 完成：sites=%d vertices=%d edges=%d users=%d diaries=%d ratings=%d "
           "skipped_rows=%d failed_files=%d\n",
           stats.sites, stats.vertices, stats.edges, stats.users, stats.diaries,
           stats.ratings, stats.skipped_rows, stats.failed_files);
    print_table_counts(db);

    sqlite3_close(db);
    return (stats.failed_files > 0) ? 1 : 0;
}
