/* S4 · 数据访问层实现（SQLite C API）。
 * 要点：
 *  - 全部参数走 sqlite3_prepare/bind，杜绝 SQL 拼接注入；
 *  - 密码不落明文：sha256(salt + ":" + password)，与 tools/gen_seed.py 一致；
 *  - 日记正文 Huffman 压缩后落盘，库中只存 compressed_path；
 *  - 评分用 (diary_id,user_id) 主键去重，写后重算 avg_rating。 */
#include "dbmanager.h"
#include "compress.h"

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>

/* ------------------------------------------------------------------ */
/* 内部结构                                                            */
/* ------------------------------------------------------------------ */

struct DbManager {
    sqlite3 *db;
    char     last_error[256];
};

/* sha256 上下文（FIPS 180-4 实现，仅用于口令散列） */
typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  buffer[64];
    size_t   buflen;
} Sha256;

static const uint32_t SHA_K[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,
    0x923f82a4u,0xab1c5ed5u,0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,
    0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,0xe49b69c1u,0xefbe4786u,
    0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,
    0x06ca6351u,0x14292967u,0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,
    0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,0xa2bfe8a1u,0xa81a664bu,
    0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,
    0x5b9cca4fu,0x682e6ff3u,0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,
    0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
};

#define SHA_ROTR(x,n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_init(Sha256 *c)
{
    c->state[0]=0x6a09e667u; c->state[1]=0xbb67ae85u; c->state[2]=0x3c6ef372u;
    c->state[3]=0xa54ff53au; c->state[4]=0x510e527fu; c->state[5]=0x9b05688cu;
    c->state[6]=0x1f83d9abu; c->state[7]=0x5be0cd19u;
    c->bitlen = 0; c->buflen = 0;
}

static void sha256_block(Sha256 *c, const uint8_t *p)
{
    uint32_t w[64], a,b,cc,d,e,f,g,h;
    int i;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16)
             | ((uint32_t)p[i*4+2] << 8) | (uint32_t)p[i*4+3];
    }
    for (; i < 64; i++) {
        uint32_t s0 = SHA_ROTR(w[i-15],7) ^ SHA_ROTR(w[i-15],18) ^ (w[i-15] >> 3);
        uint32_t s1 = SHA_ROTR(w[i-2],17) ^ SHA_ROTR(w[i-2],19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    a=c->state[0]; b=c->state[1]; cc=c->state[2]; d=c->state[3];
    e=c->state[4]; f=c->state[5]; g=c->state[6]; h=c->state[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = SHA_ROTR(e,6) ^ SHA_ROTR(e,11) ^ SHA_ROTR(e,25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + SHA_K[i] + w[i];
        uint32_t S0 = SHA_ROTR(a,2) ^ SHA_ROTR(a,13) ^ SHA_ROTR(a,22);
        uint32_t mj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + mj;
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->state[0]+=a; c->state[1]+=b; c->state[2]+=cc; c->state[3]+=d;
    c->state[4]+=e; c->state[5]+=f; c->state[6]+=g; c->state[7]+=h;
}

static void sha256_update(Sha256 *c, const uint8_t *data, size_t len)
{
    size_t i;
    c->bitlen += (uint64_t)len * 8u;
    for (i = 0; i < len; i++) {
        c->buffer[c->buflen++] = data[i];
        if (c->buflen == 64) { sha256_block(c, c->buffer); c->buflen = 0; }
    }
}

static void sha256_final(Sha256 *c, uint8_t out[32])
{
    size_t i = c->buflen;
    uint64_t bits = c->bitlen;
    int k;
    c->buffer[i++] = 0x80;
    if (i > 56) {
        while (i < 64) c->buffer[i++] = 0;
        sha256_block(c, c->buffer);
        i = 0;
    }
    while (i < 56) c->buffer[i++] = 0;
    for (k = 0; k < 8; k++) {
        c->buffer[i++] = (uint8_t)(bits >> (56 - 8*k));
    }
    sha256_block(c, c->buffer);
    for (k = 0; k < 8; k++) {
        out[k*4]   = (uint8_t)(c->state[k] >> 24);
        out[k*4+1] = (uint8_t)(c->state[k] >> 16);
        out[k*4+2] = (uint8_t)(c->state[k] >> 8);
        out[k*4+3] = (uint8_t)(c->state[k]);
    }
}

/* 计算 sha256(salt ":" password) 的十六进制串，写入 out（至少 65 字节）。
 * 与 tools/gen_seed.py 的 hashlib.sha256(f"{salt}:{pwd}") 完全一致。 */
static void hash_password(const char *salt, const char *password, char out[65])
{
    Sha256 c;
    uint8_t digest[32];
    int i;
    sha256_init(&c);
    if (salt)     sha256_update(&c, (const uint8_t *)salt, strlen(salt));
    sha256_update(&c, (const uint8_t *)":", 1);
    if (password) sha256_update(&c, (const uint8_t *)password, strlen(password));
    sha256_final(&c, digest);
    for (i = 0; i < 32; i++) {
        sprintf(out + i*2, "%02x", digest[i]);
    }
    out[64] = '\0';
}

/* ------------------------------------------------------------------ */
/* 句柄与错误                                                          */
/* ------------------------------------------------------------------ */

static void set_err(DbManager *db, const char *fmt, ...)
{
    va_list ap;
    if (!db) return;
    va_start(ap, fmt);
    vsnprintf(db->last_error, sizeof db->last_error, fmt, ap);
    va_end(ap);
}

const char *dbmanager_last_error(DbManager *db)
{
    return db ? db->last_error : "null db";
}

/* 执行一条无返回结果的 SQL（出错时把 sqlite 错误写进 last_error） */
static int exec_sql(sqlite3 *db, const char *sql, DbManager *mgr)
{
    char *msg = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &msg) != SQLITE_OK) {
        if (mgr) set_err(mgr, "sql: %s", msg ? msg : "unknown");
        sqlite3_free(msg);
        return DB_ERR_SQL;
    }
    sqlite3_free(msg);
    return DB_OK;
}

DbManager *dbmanager_open(const char *path, int *err_out)
{
    DbManager *mgr;
    sqlite3 *db = NULL;
    int rc;

    if (err_out) *err_out = DB_OK;
    if (!path || !*path) { if (err_out) *err_out = DB_ERR_INVALID_ARG; return NULL; }

    mgr = (DbManager *)calloc(1, sizeof(DbManager));
    if (!mgr) { if (err_out) *err_out = DB_ERR_NOMEM; return NULL; }

    rc = sqlite3_open_v2(path, &db,
                         SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    if (rc != SQLITE_OK || !db) {
        set_err(mgr, "open failed: %s", db ? sqlite3_errmsg(db) : "alloc");
        if (db) sqlite3_close(db);
        free(mgr);
        if (err_out) *err_out = DB_ERR_OPEN;
        return NULL;
    }
    mgr->db = db;

    /* 外键约束：schema.sql 依赖 ON DELETE CASCADE / SET NULL */
    if (exec_sql(db, "PRAGMA foreign_keys = ON;", mgr) != DB_OK) {
        dbmanager_close(mgr);
        if (err_out) *err_out = DB_ERR_SCHEMA;
        return NULL;
    }

    /* 建表（幂等：IF NOT EXISTS，与 schema.sql 结构一致） */
    static const char *DDL[] = {
        "CREATE TABLE IF NOT EXISTS sites ("
        " id INTEGER PRIMARY KEY,"
        " name TEXT NOT NULL,"
        " kind TEXT NOT NULL CHECK (kind IN ('campus','scenic')),"
        " city TEXT DEFAULT '',"
        " heat INTEGER NOT NULL DEFAULT 0,"
        " rating REAL NOT NULL DEFAULT 0.0,"
        " created_at TEXT DEFAULT (datetime('now')))",

        "CREATE TABLE IF NOT EXISTS users ("
        " id INTEGER PRIMARY KEY,"
        " username TEXT NOT NULL UNIQUE,"
        " password_hash TEXT NOT NULL,"
        " salt TEXT NOT NULL,"
        " interest_tags TEXT DEFAULT '',"
        " created_at TEXT DEFAULT (datetime('now')))",

        "CREATE TABLE IF NOT EXISTS diaries ("
        " id INTEGER PRIMARY KEY,"
        " author_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
        " title TEXT NOT NULL,"
        " destination_id INTEGER REFERENCES sites(id) ON DELETE SET NULL,"
        " tags TEXT DEFAULT '',"
        " content TEXT NOT NULL,"
        " media_paths TEXT DEFAULT '',"
        " views INTEGER NOT NULL DEFAULT 0,"
        " avg_rating REAL NOT NULL DEFAULT 0.0,"
        " compressed_path TEXT DEFAULT '',"
        " created_at TEXT DEFAULT (datetime('now')))",

        "CREATE TABLE IF NOT EXISTS diary_ratings ("
        " diary_id INTEGER NOT NULL REFERENCES diaries(id) ON DELETE CASCADE,"
        " user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,"
        " score INTEGER NOT NULL CHECK (score BETWEEN 1 AND 5),"
        " created_at TEXT DEFAULT (datetime('now')),"
        " PRIMARY KEY (diary_id, user_id))",

        "CREATE INDEX IF NOT EXISTS idx_diaries_dest ON diaries(destination_id)",
        "CREATE INDEX IF NOT EXISTS idx_diaries_author ON diaries(author_id)",
        "CREATE INDEX IF NOT EXISTS idx_diaries_title ON diaries(title)",
        NULL
    };
    for (int i = 0; DDL[i]; i++) {
        if (exec_sql(db, DDL[i], mgr) != DB_OK) {
            dbmanager_close(mgr);
            if (err_out) *err_out = DB_ERR_SCHEMA;
            return NULL;
        }
    }

    if (err_out) *err_out = DB_OK;
    return mgr;
}

void dbmanager_close(DbManager *db)
{
    if (!db) return;
    if (db->db) sqlite3_close(db->db);
    free(db);
}

/* ------------------------------------------------------------------ */
/* 用户                                                                */
/* ------------------------------------------------------------------ */

int dbmanager_login(DbManager *db, const char *username, const char *password,
                    int *out_user_id)
{
    sqlite3_stmt *st = NULL;
    const char *sql = "SELECT id, password_hash, salt FROM users WHERE username = ?";
    int rc = DB_ERR_SQL;

    if (!db || !username || !*username || !password || !out_user_id) {
        if (db) set_err(db, "invalid arg");
        return DB_ERR_INVALID_ARG;
    }
    if (sqlite3_prepare_v2(db->db, sql, -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(st) == SQLITE_ROW) {
        int id = sqlite3_column_int(st, 0);
        const unsigned char *stored = sqlite3_column_text(st, 1);
        const unsigned char *salt   = sqlite3_column_text(st, 2);
        char computed[65];
        hash_password((const char *)salt, password, computed);
        if (stored && strcmp((const char *)stored, computed) == 0) {
            *out_user_id = id;
            rc = DB_OK;
        } else {
            rc = DB_ERR_BAD_PASSWORD;
        }
    } else {
        rc = DB_ERR_NO_SUCH_USER;
    }
    sqlite3_finalize(st);
    return rc;
}

int dbmanager_register_user(DbManager *db, const char *username, const char *password,
                            const char *interest_tags, int *out_user_id)
{
    sqlite3_stmt *st = NULL;
    const char *sql =
        "INSERT INTO users (username, password_hash, salt, interest_tags) "
        "VALUES (?, ?, ?, ?)";
    char salt[64];
    char hash[65];
    int rc;

    if (!db || !username || !*username || !password || !*password) {
        if (db) set_err(db, "invalid arg");
        return DB_ERR_INVALID_ARG;
    }
    /* 盐 = 用户名 + 固定后缀，与 gen_seed.py 的 "{name}_salt" 一致 */
    snprintf(salt, sizeof salt, "%s_salt", username);
    hash_password(salt, password, hash);

    if (sqlite3_prepare_v2(db->db, sql, -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_text(st, 1, username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, hash, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, salt, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 4, interest_tags ? interest_tags : "", -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(st);
    if (rc == SQLITE_DONE) {
        if (out_user_id) *out_user_id = sqlite3_last_insert_rowid(db->db);
        rc = DB_OK;
    } else if (rc == SQLITE_CONSTRAINT) {
        rc = DB_ERR_CONSTRAINT;
        set_err(db, "username already exists");
    } else {
        rc = DB_ERR_SQL;
        set_err(db, "insert: %s", sqlite3_errmsg(db->db));
    }
    sqlite3_finalize(st);
    return rc;
}

int dbmanager_get_user_tags(DbManager *db, int user_id, char **out_tags)
{
    sqlite3_stmt *st = NULL;
    const char *sql = "SELECT interest_tags FROM users WHERE id = ?";
    int rc = DB_ERR_NOT_FOUND;

    if (!db || !out_tags) { if (db) set_err(db, "invalid arg"); return DB_ERR_INVALID_ARG; }
    *out_tags = NULL;

    if (sqlite3_prepare_v2(db->db, sql, -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, user_id);
    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *t = sqlite3_column_text(st, 0);
        *out_tags = strdup(t ? (const char *)t : "");
        rc = *out_tags ? DB_OK : DB_ERR_NOMEM;
    }
    sqlite3_finalize(st);
    return rc;
}

/* ------------------------------------------------------------------ */
/* 压缩落盘 / 解压还原                                                  */
/* ------------------------------------------------------------------ */

/* 把 content 压缩写入 <compress_dir>/diary_<id>.z，返回 malloc 的相对路径。
 * id 必须已存在（用真实 diary id 命名文件）。失败返回 NULL。 */
static char *write_compressed(DbManager *db, int diary_id,
                              const char *content, const char *compress_dir)
{
    unsigned char *enc = NULL;
    size_t enc_len = 0;
    char path[512];
    FILE *fp;

    (void)db;
    if (!content || !compress_dir || !*compress_dir) return NULL;

    if (huff_encode((const unsigned char *)content, strlen(content),
                    &enc, &enc_len) != 0) {
        set_err(db, "huffman encode failed");
        return NULL;
    }
    snprintf(path, sizeof path, "%s/diary_%d.z", compress_dir, diary_id);
    fp = fopen(path, "wb");
    if (!fp) {
        free(enc);
        set_err(db, "cannot write %s", path);
        return NULL;
    }
    if (enc_len > 0 && fwrite(enc, 1, enc_len, fp) != enc_len) {
        fclose(fp); free(enc);
        set_err(db, "short write %s", path);
        return NULL;
    }
    fclose(fp);
    free(enc);
    return strdup(path);
}

/* 从压缩文件还原正文，调用方 free。文件缺失或损坏返回 NULL。 */
static char *read_compressed(const char *path)
{
    FILE *fp;
    long sz;
    unsigned char *buf;
    unsigned char *dec = NULL;
    size_t dec_len = 0;

    if (!path || !*path) return NULL;
    fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0) { fclose(fp); return NULL; }

    buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return NULL;
    }
    fclose(fp);

    if (huff_decode(buf, (size_t)sz, &dec, &dec_len) != 0) {
        free(buf);
        return NULL;
    }
    free(buf);
    /* 保证以 NUL 结尾，便于当 C 字符串用 */
    {
        char *s = (char *)malloc(dec_len + 1);
        if (!s) { free(dec); return NULL; }
        memcpy(s, dec, dec_len);
        s[dec_len] = '\0';
        free(dec);
        return s;
    }
}

/* ------------------------------------------------------------------ */
/* 日记 CRUD                                                           */
/* ------------------------------------------------------------------ */

int dbmanager_create_diary(DbManager *db, int author_id, const char *title,
                           int destination_id, const char *tags,
                           const char *content, const char *media_paths,
                           const char *compress_dir, int *out_diary_id)
{
    sqlite3_stmt *st = NULL;
    const char *sql =
        "INSERT INTO diaries (author_id, title, destination_id, tags, content, "
        " media_paths, views, avg_rating, compressed_path) "
        "VALUES (?, ?, ?, ?, '', ?, 0, 0.0, '')";
    char *cpath = NULL;
    int rc;
    int id;

    if (!db || !title || !*title || !content || !out_diary_id) {
        if (db) set_err(db, "invalid arg");
        return DB_ERR_INVALID_ARG;
    }

    if (sqlite3_prepare_v2(db->db, sql, -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, author_id);
    sqlite3_bind_text(st, 2, title, -1, SQLITE_TRANSIENT);
    if (destination_id > 0) sqlite3_bind_int(st, 3, destination_id);
    else                    sqlite3_bind_null(st, 3);
    sqlite3_bind_text(st, 4, tags ? tags : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 5, media_paths ? media_paths : "", -1, SQLITE_TRANSIENT);

    rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) {
        rc = (rc == SQLITE_CONSTRAINT) ? DB_ERR_CONSTRAINT : DB_ERR_SQL;
        set_err(db, "insert diary: %s", sqlite3_errmsg(db->db));
        return rc;
    }
    id = sqlite3_last_insert_rowid(db->db);

    /* 压缩正文落盘，并把路径写回 */
    cpath = write_compressed(db, id, content, compress_dir);
    if (!cpath) return DB_ERR_SQL;

    {
        sqlite3_stmt *u = NULL;
        if (sqlite3_prepare_v2(db->db,
                "UPDATE diaries SET compressed_path = ? WHERE id = ?",
                -1, &u, NULL) != SQLITE_OK) {
            free(cpath);
            set_err(db, "prepare update: %s", sqlite3_errmsg(db->db));
            return DB_ERR_SQL;
        }
        sqlite3_bind_text(u, 1, cpath, -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(u, 2, id);
        sqlite3_step(u);
        sqlite3_finalize(u);
    }
    free(cpath);

    *out_diary_id = id;
    return DB_OK;
}

int dbmanager_get_diary(DbManager *db, int diary_id,
                        char **out_title, char **out_tags, char **out_content,
                        int *out_author_id, int *out_destination_id,
                        int *out_views, double *out_avg_rating,
                        char **out_created_at)
{
    sqlite3_stmt *st = NULL;
    const char *sql =
        "SELECT title, tags, content, author_id, destination_id, views, "
        " avg_rating, created_at, compressed_path "
        "FROM diaries WHERE id = ?";
    int rc = DB_ERR_NOT_FOUND;

    if (!db) { return DB_ERR_INVALID_ARG; }
    if (out_title)      *out_title = NULL;
    if (out_tags)       *out_tags = NULL;
    if (out_content)    *out_content = NULL;
    if (out_created_at) *out_created_at = NULL;

    if (sqlite3_prepare_v2(db->db, sql, -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, diary_id);

    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *cpath = sqlite3_column_text(st, 8);
        if (out_title) {
            const unsigned char *t = sqlite3_column_text(st, 0);
            *out_title = strdup(t ? (const char *)t : "");
        }
        if (out_tags) {
            const unsigned char *t = sqlite3_column_text(st, 1);
            *out_tags = strdup(t ? (const char *)t : "");
        }
        if (out_content) {
            /* 优先从压缩文件还原；文件缺失时回退到库内占位内容 */
            *out_content = (cpath && *cpath) ? read_compressed((const char *)cpath) : NULL;
            if (!*out_content) {
                const unsigned char *c = sqlite3_column_text(st, 2);
                *out_content = strdup(c ? (const char *)c : "");
            }
        }
        if (out_author_id)      *out_author_id = sqlite3_column_int(st, 3);
        if (out_destination_id) {
            *out_destination_id = sqlite3_column_type(st, 4) == SQLITE_NULL
                                ? 0 : sqlite3_column_int(st, 4);
        }
        if (out_views)      *out_views = sqlite3_column_int(st, 5);
        if (out_avg_rating) *out_avg_rating = sqlite3_column_double(st, 6);
        if (out_created_at) {
            const unsigned char *t = sqlite3_column_text(st, 7);
            *out_created_at = strdup(t ? (const char *)t : "");
        }
        rc = DB_OK;
    }
    sqlite3_finalize(st);
    return rc;
}

int dbmanager_update_diary(DbManager *db, int diary_id, int author_id,
                           const char *title, const char *tags,
                           const char *content, const char *compress_dir)
{
    sqlite3_stmt *st = NULL;
    const char *sql =
        "UPDATE diaries SET title = ?, tags = ?, content = ? "
        "WHERE id = ? AND author_id = ?";
    int rc;

    if (!db || !title || !content) { if (db) set_err(db, "invalid arg"); return DB_ERR_INVALID_ARG; }

    if (sqlite3_prepare_v2(db->db, sql, -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_text(st, 1, title, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, tags ? tags : "", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 3, content, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, 4, diary_id);
    sqlite3_bind_int(st, 5, author_id);

    rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) {
        set_err(db, "update: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    if (sqlite3_changes(db->db) == 0) {
        set_err(db, "not found or not owner");
        return DB_ERR_CONSTRAINT;   /* 不存在或非作者 */
    }
    /* 正文变了，重新压缩落盘（覆盖同名文件） */
    {
        char *cpath = write_compressed(db, diary_id, content, compress_dir);
        if (!cpath) return DB_ERR_SQL;
        free(cpath);
    }
    return DB_OK;
}

int dbmanager_delete_diary(DbManager *db, int diary_id, int author_id)
{
    sqlite3_stmt *st = NULL;
    sqlite3_stmt *q  = NULL;
    const unsigned char *cpath = NULL;
    char pathbuf[512];
    int rc;

    if (!db) return DB_ERR_INVALID_ARG;

    /* 先取压缩文件路径，删行后再删文件 */
    if (sqlite3_prepare_v2(db->db,
            "SELECT compressed_path FROM diaries WHERE id = ? AND author_id = ?",
            -1, &q, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(q, 1, diary_id);
    sqlite3_bind_int(q, 2, author_id);
    if (sqlite3_step(q) == SQLITE_ROW) {
        cpath = sqlite3_column_text(q, 0);
        if (cpath) snprintf(pathbuf, sizeof pathbuf, "%s", (const char *)cpath);
        else pathbuf[0] = '\0';
    }
    sqlite3_finalize(q);
    if (pathbuf[0] == '\0') {
        set_err(db, "not found or not owner");
        return DB_ERR_CONSTRAINT;
    }

    if (sqlite3_prepare_v2(db->db, "DELETE FROM diaries WHERE id = ?",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, diary_id);
    rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) {
        set_err(db, "delete: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    remove(pathbuf);   /* 删压缩文件；不存在也无妨 */
    return DB_OK;
}

int dbmanager_bump_views(DbManager *db, int diary_id)
{
    sqlite3_stmt *st = NULL;
    int rc;
    if (!db) return DB_ERR_INVALID_ARG;
    if (sqlite3_prepare_v2(db->db,
            "UPDATE diaries SET views = views + 1 WHERE id = ?",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, diary_id);
    rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_DONE) { set_err(db, "bump: %s", sqlite3_errmsg(db->db)); return DB_ERR_SQL; }
    return sqlite3_changes(db->db) > 0 ? DB_OK : DB_ERR_NOT_FOUND;
}

int dbmanager_rate_diary(DbManager *db, int diary_id, int user_id, int score)
{
    sqlite3_stmt *st = NULL;
    int rc;

    if (!db || score < 1 || score > 5) {
        if (db) set_err(db, "invalid score");
        return DB_ERR_INVALID_ARG;
    }
    if (sqlite3_prepare_v2(db->db,
            "INSERT INTO diary_ratings (diary_id, user_id, score) VALUES (?,?,?)",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, diary_id);
    sqlite3_bind_int(st, 2, user_id);
    sqlite3_bind_int(st, 3, score);
    rc = sqlite3_step(st);
    sqlite3_finalize(st);

    if (rc == SQLITE_CONSTRAINT) {
        set_err(db, "already rated");
        return DB_ERR_CONSTRAINT;      /* 主键去重 */
    }
    if (rc != SQLITE_DONE) {
        set_err(db, "rate: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }

    /* 重算平均分 */
    if (sqlite3_prepare_v2(db->db,
            "UPDATE diaries SET avg_rating = ("
            " SELECT AVG(score) FROM diary_ratings WHERE diary_id = ?) "
            "WHERE id = ?", -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare avg: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, diary_id);
    sqlite3_bind_int(st, 2, diary_id);
    sqlite3_step(st);
    sqlite3_finalize(st);
    return DB_OK;
}

int dbmanager_find_by_title(DbManager *db, const char *title, int *out_diary_id)
{
    sqlite3_stmt *st = NULL;
    int rc = DB_ERR_NOT_FOUND;
    if (!db || !title || !out_diary_id) { if (db) set_err(db, "invalid arg"); return DB_ERR_INVALID_ARG; }
    if (sqlite3_prepare_v2(db->db,
            "SELECT id FROM diaries WHERE title = ? LIMIT 1",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_text(st, 1, title, -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) == SQLITE_ROW) {
        *out_diary_id = sqlite3_column_int(st, 0);
        rc = DB_OK;
    }
    sqlite3_finalize(st);
    return rc;
}

int dbmanager_list_by_destination(DbManager *db, int destination_id,
                                 int **out_ids, int *out_count)
{
    sqlite3_stmt *st = NULL;
    int cap = 8, n = 0;
    int *ids = NULL;

    if (!db || !out_ids || !out_count) { if (db) set_err(db, "invalid arg"); return DB_ERR_INVALID_ARG; }
    *out_ids = NULL; *out_count = 0;

    ids = (int *)malloc(sizeof(int) * cap);
    if (!ids) { set_err(db, "oom"); return DB_ERR_NOMEM; }

    if (sqlite3_prepare_v2(db->db,
            "SELECT id FROM diaries WHERE destination_id = ? ORDER BY id",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        free(ids);
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, destination_id);
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (n == cap) {
            int *tmp = (int *)realloc(ids, sizeof(int) * cap * 2);
            if (!tmp) { free(ids); sqlite3_finalize(st); set_err(db, "oom"); return DB_ERR_NOMEM; }
            ids = tmp; cap *= 2;
        }
        ids[n++] = sqlite3_column_int(st, 0);
    }
    sqlite3_finalize(st);
    *out_ids = ids;
    *out_count = n;
    return DB_OK;
}

int dbmanager_list_sites(DbManager *db, int **out_ids, char ***out_names, int *out_count)
{
    sqlite3_stmt *st = NULL;
    int cap = 16, n = 0;
    int *ids = NULL;
    char **names = NULL;

    if (!db || !out_ids || !out_names || !out_count) {
        if (db) set_err(db, "invalid arg");
        return DB_ERR_INVALID_ARG;
    }
    *out_ids = NULL; *out_names = NULL; *out_count = 0;

    ids = (int *)malloc(sizeof(int) * (size_t)cap);
    names = (char **)calloc((size_t)cap, sizeof(char *));
    if (!ids || !names) {
        free(ids); free(names);
        set_err(db, "oom");
        return DB_ERR_NOMEM;
    }

    if (sqlite3_prepare_v2(db->db,
            "SELECT id, name FROM sites ORDER BY id",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        free(ids); free(names);
        return DB_ERR_SQL;
    }
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (n == cap) {
            int *ti = (int *)realloc(ids, sizeof(int) * (size_t)cap * 2);
            char **tn = (char **)realloc(names, sizeof(char *) * (size_t)cap * 2);
            if (!ti || !tn) {
                if (ti) ids = ti;
                if (tn) names = tn;
                /* 释放已分配部分后报错 */
                for (int k = 0; k < n; k++) free(names[k]);
                free(ids); free(names);
                sqlite3_finalize(st);
                set_err(db, "oom");
                return DB_ERR_NOMEM;
            }
            ids = ti; names = tn; cap *= 2;
        }
        ids[n] = sqlite3_column_int(st, 0);
        const unsigned char *nm = sqlite3_column_text(st, 1);
        names[n] = strdup(nm ? (const char *)nm : "");
        if (!names[n]) {
            for (int k = 0; k <= n; k++) free(names[k]);
            free(ids); free(names);
            sqlite3_finalize(st);
            set_err(db, "oom");
            return DB_ERR_NOMEM;
        }
        n++;
    }
    sqlite3_finalize(st);
    *out_ids = ids;
    *out_names = names;
    *out_count = n;
    return DB_OK;
}

int dbmanager_site_graph_size(DbManager *db, int site_id,
                             int *out_n_vertices, int *out_n_edges)
{
    sqlite3_stmt *st = NULL;
    int rc;

    if (!db || !out_n_vertices || !out_n_edges) {
        if (db) set_err(db, "invalid arg");
        return DB_ERR_INVALID_ARG;
    }
    *out_n_vertices = 0; *out_n_edges = 0;

    /* 先确认景区存在 */
    if (sqlite3_prepare_v2(db->db, "SELECT 1 FROM sites WHERE id = ?",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, site_id);
    rc = sqlite3_step(st);
    sqlite3_finalize(st);
    if (rc != SQLITE_ROW) {
        set_err(db, "no such site");
        return DB_ERR_NOT_FOUND;
    }

    if (sqlite3_prepare_v2(db->db,
            "SELECT (SELECT COUNT(*) FROM vertices WHERE site_id = ?),"
            "       (SELECT COUNT(*) FROM edges    WHERE site_id = ?)",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        return DB_ERR_SQL;
    }
    sqlite3_bind_int(st, 1, site_id);
    sqlite3_bind_int(st, 2, site_id);
    if (sqlite3_step(st) == SQLITE_ROW) {
        *out_n_vertices = sqlite3_column_int(st, 0);
        *out_n_edges = sqlite3_column_int(st, 1);
    }
    sqlite3_finalize(st);
    return DB_OK;
}

int dbmanager_list_users(DbManager *db, char ***out_names, int *out_count)
{
    sqlite3_stmt *st = NULL;
    int cap = 16, n = 0;
    char **names = NULL;

    if (!db || !out_names || !out_count) {
        if (db) set_err(db, "invalid arg");
        return DB_ERR_INVALID_ARG;
    }
    *out_names = NULL; *out_count = 0;

    names = (char **)calloc((size_t)cap, sizeof(char *));
    if (!names) { set_err(db, "oom"); return DB_ERR_NOMEM; }

    if (sqlite3_prepare_v2(db->db,
            "SELECT username FROM users ORDER BY id",
            -1, &st, NULL) != SQLITE_OK) {
        set_err(db, "prepare: %s", sqlite3_errmsg(db->db));
        free(names);
        return DB_ERR_SQL;
    }
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (n == cap) {
            char **tn = (char **)realloc(names, sizeof(char *) * (size_t)cap * 2);
            if (!tn) {
                for (int k = 0; k < n; k++) free(names[k]);
                free(names);
                sqlite3_finalize(st);
                set_err(db, "oom");
                return DB_ERR_NOMEM;
            }
            names = tn; cap *= 2;
        }
        const unsigned char *nm = sqlite3_column_text(st, 0);
        names[n] = strdup(nm ? (const char *)nm : "");
        if (!names[n]) {
            for (int k = 0; k <= n; k++) free(names[k]);
            free(names);
            sqlite3_finalize(st);
            set_err(db, "oom");
            return DB_ERR_NOMEM;
        }
        n++;
    }
    sqlite3_finalize(st);
    *out_names = names;
    *out_count = n;
    return DB_OK;
}
