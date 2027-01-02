/* W1 契约草案（归属 A：feature/algo-graph）。
 * 字段严格照抄 A-图-最短路-分层图.md §2，用于让 C 的 4 个头文件存根在 W1 编过；
 * A 在自己的分支接管确认，任何字段改动须 A + B + C 三方同步。 */
#ifndef TYPES_H
#define TYPES_H
#include <stddef.h>

#define MODE_WALK    0
#define MODE_BICYCLE 1
#define MODE_EBIKE   2
#define MODE_COUNT   3

/* 前向星有向图（扁平数组，无指针链表） */
typedef struct {
    int site_id;
    int n, m, cap_m;
    int *head;              /* [n] 每个顶点第一条边下标，-1 表示无边 */
    int *to;                /* [m] 边终点：0..n-1 局部下标 */
    int *next;              /* [m] 同起点的下一条边 */
    double *wlen;           /* [m] 长度（米），对应 SCHEMA / SQL 的 length */
    double *wtime;          /* [m] 基础时间 = wlen / ideal_speed（秒） */
    unsigned char *modes;   /* [m] 位掩码 bit0 步行 / bit1 自行车 / bit2 电瓶车 */
    int *eid;               /* [m] 数据库原始边 id */
    double *vx, *vy;        /* [n] 米制局部坐标，对应 SCHEMA / SQL 的 x / y */
    int *vtype;             /* [n] 0 路口 1 建筑 2 设施 3 出入口 */
} Graph;

/* 一次规划结果，交给 C 转成 QVector<PathPoint> */
typedef struct {
    int *vids;
    int *eids;
    int len;
    double total_dist;      /* 米 */
    double total_time;      /* 秒（按查询时刻拥挤度） */
} Path;
#endif
