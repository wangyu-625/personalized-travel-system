/* S6 · Qt 侧视图类型（界面只认这些，永不直接接触 const Graph*）。
 * 转换只发生在 services/convert.* 一处；界面拿到的就是 QString/QVector，
 * 不再出现裸 C 指针与手写字节。 */
#ifndef SERVICES_VIEWTYPES_H
#define SERVICES_VIEWTYPES_H

#include <QString>
#include <QVector>

/* 路径上的一个顶点：供 QPainter 连线与右侧步骤列表渲染。
 * 字段对应《数据流转与算法数据形态.md》§4.4：x, y, name, mode。 */
struct PathPoint {
    int     vid = -1;      /* 顶点 id（数据库 vertices.local_vid 语义） */
    int     eid = -1;      /* 到达该顶点的边 id；起点为 -1 */
    double  x = 0.0;       /* 米制局部坐标（QPainter 用，y 轴由界面翻转） */
    double  y = 0.0;
    QString name;          /* 顶点名 */
    int     mode = 0;      /* 交通方式：0 步行 / 1 自行车 / 2 电瓶车（MODE_*） */
    double  cum_dist = 0.0;/* 自起点累计距离（米） */
    double  cum_time = 0.0;/* 自起点累计时间（秒） */
};

/* 场所/推荐列表的一项：供 QListWidget 渲染。
 * 场所查询用 path_dist/path_time（路径距离，非直线距离）；推荐用 score。 */
struct PlaceItem {
    int     vid = -1;
    QString name;
    QString category;      /* 类别名（图书馆/食堂/洗手间…） */
    double  path_dist = 0.0; /* 路径距离（米） */
    double  path_time = 0.0; /* 路径时间（秒） */
    double  score = 0.0;     /* 推荐综合分 */
};

/* 顶点元数据：名称/类别不在 Graph 里（Graph 只带坐标与类型），
 * 由数据层从 vertices 表载入后传入转换函数，避免界面回查数据库。 */
struct VertexMeta {
    int     local_vid = -1; /* 图内局部下标 0..n-1 */
    QString name;
    QString category;
    int     vtype = 0;      /* 0 路口 / 1 建筑 / 2 设施 / 3 出入口 */
};

#endif /* SERVICES_VIEWTYPES_H */
