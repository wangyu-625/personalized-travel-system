/* S6 · 类型转换层：C 算法结构体 <-> Qt 视图类型。
 *
 * 铁律（对应验收点「QString::toUtf8().constData() 生命周期不悬垂」）：
 *   - 把 C 的 char* 转成 QString 时，必须在同一表达式内用 QString::fromUtf8(ptr)
 *     完成拷贝，绝不保存指向临时 QByteArray 的 constData() 指针；
 *   - 本层输出的 QVector/QString 都是值语义，调用方 free 掉 C 缓冲后仍安全。
 *
 * 转换只在这里发生；界面代码里不会再出现 const Graph* 或裸 char*。 */
#ifndef SERVICES_CONVERT_H
#define SERVICES_CONVERT_H

#include "viewtypes.h"
#include "types.h"
#include "nearby.h"

/* Path -> QVector<PathPoint>。
 * 坐标取自 g.vx/g.vy，名称/类别取自 meta（按 local_vid 匹配）。
 * meta 中找不到对应顶点时 name 置空、不报错（路口本就没有名字）。 */
QVector<PathPoint> path_to_points(const Path &path, const Graph &g,
                                  const QVector<VertexMeta> &meta);

/* QVector<PathPoint> -> Path（反向，供测试/回传）。
 * 返回的 Path.vids/eids 由本函数 malloc，调用方必须用 path_free() 释放。 */
Path points_to_path(const QVector<PathPoint> &pts);
void path_free(Path &p);

/* NearbyItem[] -> QVector<PlaceItem>。
 * dist/time 即路径距离/时间（nearby_query 已按路径距离升序），名称取自 meta。 */
QVector<PlaceItem> nearby_to_places(const NearbyItem *items, int n,
                                    const QVector<VertexMeta> &meta);

/* 从 meta 里按 local_vid 找顶点；找不到返回 nullptr。 */
const VertexMeta *find_meta(const QVector<VertexMeta> &meta, int local_vid);

#endif /* SERVICES_CONVERT_H */
