/* S4 dbmanager 单元测试：登录、日记 CRUD、浏览+1、评分去重、压缩落盘。
 * 手工编译：gcc -std=c11 -Wall -Wextra -Isource_code/include \
 *     source_code/src/app/dbmanager.c source_code/src/core/compress.c \
 *     tests/test_dbmanager.c -lsqlite3 -o tests/out/test_dbmanager.exe
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dbmanager.h"

static int fails = 0;

#define CHECK(cond, msg) \
    do { if (!(cond)) { printf("[FAIL] %s (line %d)\n", msg, __LINE__); fails++; } \
         else { printf("[ OK ] %s\n", msg); } } while (0)

static void test_login(DbManager *db)
{
    int uid = 0, rc;

    rc = dbmanager_register_user(db, "alice", "secret123", "摄影,美食", &uid);
    CHECK(rc == DB_OK, "register alice");
    CHECK(uid > 0, "register returns valid id");

    rc = dbmanager_login(db, "alice", "secret123", &uid);
    CHECK(rc == DB_OK, "login correct password");

    rc = dbmanager_login(db, "alice", "wrongpass", &uid);
    CHECK(rc == DB_ERR_BAD_PASSWORD, "login wrong password rejected");

    rc = dbmanager_login(db, "nobody", "x", &uid);
    CHECK(rc == DB_ERR_NO_SUCH_USER, "login nonexistent user");

    /* 重复用户名应被唯一约束拒绝 */
    rc = dbmanager_register_user(db, "alice", "other", NULL, &uid);
    CHECK(rc == DB_ERR_CONSTRAINT, "duplicate username rejected");

    /* 兴趣标签可取回 */
    char *tags = NULL;
    rc = dbmanager_get_user_tags(db, uid, &tags);
    CHECK(rc == DB_OK && tags && strcmp(tags, "摄影,美食") == 0, "interest tags retrievable");
    free(tags);
}

static void test_diary_crud(DbManager *db, const char *compress_dir)
{
    int author = 0, did = 0, rc;
    const char *title = "银杏季的日记";
    const char *body  = "今天去了图书馆前的银杏道，落叶铺满地面，阳光很好。";

    rc = dbmanager_register_user(db, "bob", "pw123456", NULL, &author);
    CHECK(rc == DB_OK, "register author for diary");

    /* 新建 */
    rc = dbmanager_create_diary(db, author, title, 0, "校园,银杏", body, "",
                                compress_dir, &did);
    CHECK(rc == DB_OK && did > 0, "create diary");

    /* 读取：正文应从压缩文件还原，与原文一致 */
    char *t = NULL, *g = NULL, *c = NULL, *ca = NULL;
    int a_id = 0, dest = 0, views = 0;
    double avg = 0;
    rc = dbmanager_get_diary(db, did, &t, &g, &c, &a_id, &dest, &views, &avg, &ca);
    CHECK(rc == DB_OK, "get diary");
    CHECK(t && strcmp(t, title) == 0, "title round-trip");
    CHECK(c && strcmp(c, body) == 0, "content round-trip via compression");
    CHECK(views == 0, "initial views is 0");
    free(t); free(g); free(c); free(ca);

    /* 浏览 +1 */
    rc = dbmanager_bump_views(db, did);
    CHECK(rc == DB_OK, "bump views");
    rc = dbmanager_bump_views(db, did);
    CHECK(rc == DB_OK, "bump views again");
    views = 0;
    dbmanager_get_diary(db, did, NULL, NULL, NULL, NULL, NULL, &views, NULL, NULL);
    CHECK(views == 2, "views accumulated to 2");

    /* 更新（仅作者） */
    rc = dbmanager_update_diary(db, did, author, "改过的标题", "校园", "新正文内容。",
                                compress_dir);
    CHECK(rc == DB_OK, "author can update diary");
    dbmanager_get_diary(db, did, &t, NULL, &c, NULL, NULL, NULL, NULL, NULL);
    CHECK(t && strcmp(t, "改过的标题") == 0, "title updated");
    CHECK(c && strcmp(c, "新正文内容。") == 0, "content re-compressed on update");
    free(t); free(c);

    /* 非作者不能更新 */
    int other = 0;
    dbmanager_register_user(db, "eve", "pw", NULL, &other);
    rc = dbmanager_update_diary(db, did, other, "hack", "", "x", compress_dir);
    CHECK(rc == DB_ERR_CONSTRAINT, "non-author cannot update");

    /* 按标题精确查询 */
    int found = 0;
    rc = dbmanager_find_by_title(db, "改过的标题", &found);
    CHECK(rc == DB_OK && found == did, "find by exact title");
    rc = dbmanager_find_by_title(db, "不存在的标题", &found);
    CHECK(rc == DB_ERR_NOT_FOUND, "find by missing title returns not found");

    /* 删除（仅作者）：非作者删不掉 */
    rc = dbmanager_delete_diary(db, did, other);
    CHECK(rc == DB_ERR_CONSTRAINT, "non-author cannot delete");

    /* 作者删除成功 */
    rc = dbmanager_delete_diary(db, did, author);
    CHECK(rc == DB_OK, "author can delete diary");
    rc = dbmanager_get_diary(db, did, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(rc == DB_ERR_NOT_FOUND, "deleted diary no longer retrievable");
}

static void test_rating_dedup(DbManager *db, const char *compress_dir)
{
    int author = 0, r1 = 0, r2 = 0, did = 0, rc;

    dbmanager_register_user(db, "carol", "pw1", NULL, &author);
    dbmanager_register_user(db, "dave", "pw2", NULL, &r1);
    dbmanager_register_user(db, "erin", "pw3", NULL, &r2);

    dbmanager_create_diary(db, author, "待评分", 0, "", "正文。", "",
                            compress_dir, &did);

    /* 第一个用户评分 5 */
    rc = dbmanager_rate_diary(db, did, r1, 5);
    CHECK(rc == DB_OK, "first rating accepted");

    /* 同一用户重复评分应被主键去重拒绝 */
    rc = dbmanager_rate_diary(db, did, r1, 4);
    CHECK(rc == DB_ERR_CONSTRAINT, "duplicate rating by same user rejected");

    /* 第二个用户评分 3，平均分应为 (5+3)/2 = 4.0 */
    rc = dbmanager_rate_diary(db, did, r2, 3);
    CHECK(rc == DB_OK, "second user rating accepted");

    double avg = 0;
    dbmanager_get_diary(db, did, NULL, NULL, NULL, NULL, NULL, NULL, &avg, NULL);
    CHECK(avg > 3.9 && avg < 4.1, "avg_rating recomputed to 4.0");

    /* 非法分值拒绝 */
    rc = dbmanager_rate_diary(db, did, r1, 0);
    CHECK(rc == DB_ERR_INVALID_ARG, "score 0 rejected");
    rc = dbmanager_rate_diary(db, did, r1, 6);
    CHECK(rc == DB_ERR_INVALID_ARG, "score 6 rejected");
}

static void test_list_by_destination(DbManager *db, const char *compress_dir)
{
    int author = 0, d1 = 0, d2 = 0, rc;
    dbmanager_register_user(db, "frank", "pw", NULL, &author);

    /* 外键保护：destination_id 指向不存在的 site 应被拒绝 */
    rc = dbmanager_create_diary(db, author, "孤儿日记", 999, "", "x", "",
                                compress_dir, &d1);
    CHECK(rc == DB_ERR_CONSTRAINT, "diary with missing destination rejected by FK");

    /* 无目的地（destination_id<=0）应允许，写 NULL */
    rc = dbmanager_create_diary(db, author, "无目的地日记", 0, "", "y", "",
                                compress_dir, &d2);
    CHECK(rc == DB_OK, "diary without destination allowed");

    int *ids = NULL, n = 0;
    rc = dbmanager_list_by_destination(db, 0, &ids, &n);
    CHECK(rc == DB_OK, "list by destination 0 (NULL dest) queryable");
    free(ids);

    rc = dbmanager_list_by_destination(db, 999, &ids, &n);
    CHECK(rc == DB_OK && n == 0, "list by empty destination returns 0");
    free(ids);
}

int main(int argc, char **argv)
{
    const char *db_path = (argc > 1) ? argv[1] : ":memory:";
    const char *compress_dir = (argc > 2) ? argv[2] : ".";
    DbManager *db;
    int err = 0;

    db = dbmanager_open(db_path, &err);
    if (!db) { printf("[FAIL] open db: err=%d\n", err); return 1; }
    printf("== dbmanager tests (db=%s) ==\n", db_path);

    test_login(db);
    test_diary_crud(db, compress_dir);
    test_rating_dedup(db, compress_dir);
    test_list_by_destination(db, compress_dir);

    dbmanager_close(db);
    printf(fails ? "\n=== 失败 %d 项 ===\n" : "\n=== 全部通过 ===\n", fails);
    return fails ? 1 : 0;
}
