# AI 辅助边界与自研清单（C / C++）

> 原则：**核心数据结构与核心算法必须自己设计、自己手写、自己讲得清**；工程外壳、重复性代码、数据与文档工作可以交给 AI，但人要审核、测试并承担责任。

---

## 一、必须自己手写（考查重点，不能用 AI 代写后原样提交）

### M1 有向图结构 `include/graph.h` + `src/core/graph.c`（成员 A）

| 函数                                                   | 功能                                    | 复杂度    |
| ---------------------------------------------------- | ------------------------------------- | ------ |
| `Graph *graph_create(int n_vertex, int n_edge_hint)` | 创建图，分配顶点/边数组与前向星 `head/next`          | O(V+E) |
| `void graph_free(Graph *g)`                          | 释放全部内存                                | O(V+E) |
| `void graph_add_vertex(Graph *g, Vertex v)`          | 加入交叉口/建筑/设施顶点                         | O(1)   |
| `void graph_add_edge(Graph *g, Edge e)`              | 加入有向边（双向路调用两次）                        | O(1)   |
| `double graph_congestion(const Edge *e, int hour)`   | 按时间段返回拥挤度 ∈ (0,1]                     | O(1)   |
| `double graph_edge_time(const Edge *e, int hour)`    | `length / (ideal_speed × congestion)` | O(1)   |
| `int graph_edge_allowed(const Edge *e, int mode)`    | 位掩码判断道路是否允许步行/自行车/电瓶车                 | O(1)   |

**验收**：能载入 200 个景区/校园、每个 ≥200 条有向边；DFS 连通性自检；内存无泄漏（Valgrind/ASan）。

### M2 二叉最小堆 `include/heap.h` + `src/core/heap.c`（A、B 共用）

| 函数                                                       | 功能                               |
| -------------------------------------------------------- | -------------------------------- |
| `MinHeap *heap_create(int capacity)` / `heap_free`       | 动态容量堆                            |
| `void heap_push(MinHeap *h, double key, int id)`         | 插入 + 上浮 sift_up，O(log n)         |
| `HeapItem heap_pop(MinHeap *h)`                          | 取最小 + 下沉 sift_down，O(log n)      |
| `void heap_replace_root(MinHeap *h, double key, int id)` | 替换堆顶并下沉（Top-K 动态更新用）             |
| `int heap_topk_offer(MinHeap *h, double key, int id)`    | 堆满 k 时仅当 `key > 堆顶` 才替换，O(log k) |

**验收**：与 `qsort` 结果对拍；随机数据下堆序性正确。

### M3 最短路与路线规划 `include/shortest_path.h` + `src/core/shortest_path.c`（成员 A）

| 函数                                                                                                                    | 功能                                                                  | 复杂度                    |
| --------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------- | ---------------------- |
| `int dijkstra(const Graph *g, int src, int weight_kind, int mode, int hour, double *dist, int *prev)`                 | 单源最短路（距离/时间两种边权），返回可达数                                              | O((V+E)log V)          |
| `int astar(const Graph *g, int src, int dst, int mode, int hour, int *out_path, double *out_cost, int *out_expanded)` | A*（欧氏启发式），返回扩展顶点数用于对比                                               | O((V+E)log V) 最坏       |
| `int dijkstra_multimodal(const Graph *g, int src, int dst, int hour, int site_type, MultimodalPath *out)`             | 分层状态图 `(vertex, mode)`：校园 walk/bicycle、景区 walk/ebike，换乘边，输出混合方式最优路径 | O((M·V + M·E)log(M·V)) |
| `int build_distance_matrix(const Graph *g, const int *targets, int n, int hour, int mode, double *mat)`               | n 次 Dijkstra 得目标点间距离矩阵                                              | O(n(V+E)log V)         |
| `int route_reconstruct(const int *prev, int src, int dst, int *path, int *len)`                                       | 由前驱数组还原路径                                                           | O(L)                   |

**验收**：手工小图 + Floyd/暴力对拍；不可达返回 -1；分层图构造含换乘样例，能选出"步行+自行车/电瓶车"混合方案。

### M4 多点途经 TSP `include/tsp.h` + `src/core/tsp.c`（成员 A）

| 函数                                                                                                    | 功能                      |
| ----------------------------------------------------------------------------------------------------- | ----------------------- |
| `int tsp_nearest_neighbor(const double *mat, int n, int start, int *order, double *cost)`             | 最近邻点法构造初始回路             |
| `int tsp_2opt(const double *mat, int n, int start, int *order, double *cost)`                         | 2-opt 途程改善直到无改进         |
| `int tsp_branch_bound(const double *mat, int n, int start, int *order, double *best_cost)`            | 回溯/分支限界求精确解（n≤8 作为对比基准） |
| `int tsp_brute_force(const double *mat, int n, int start, int *order, double *cost)`                  | 全排列暴力（仅测试用，展示 n! 增长）    |
| `int tsp_expand_route(const Graph *g, const int *order, int n, int hour, int mode, RouteResult *out)` | 把访问序列展开为逐段最短路           |

**验收**：n≤8 时 2-opt 解不劣于最近邻且接近精确解；记录近似比与耗时曲线。

### M5 Top-K 部分排序、评分与推荐 `include/topk.h` + `src/core/topk.c`（成员 B）

| 函数                                                                                                     | 功能                          |
| ------------------------------------------------------------------------------------------------------ | --------------------------- |
| `int topk_select(const double *score, const int *id, int n, int k, int *out_id, double *out_score)`    | 最小堆实现 Top-K，O(n log k)，不全排序 |
| `int topk_update(TopK *tk, double score, int id)`                                                      | 数据动态变化时的增量更新，O(log k)       |
| `double cosine_similarity(const double *a, const double *b, int dim)`                                  | 用户兴趣与目的地/日记标签相似度            |
| `double recommend_score(double heat, double rating, double interest, double w1, double w2, double w3)` | 综合推荐分                       |

**验收**：Top-K 结果集合与全排序前 k 一致（k=10、k>n、重复分边界）；动态插入 1000 次结果仍正确。

### M6 哈希表与 Trie `include/hash.h` / `include/trie.h`（成员 B）

| 函数                                                                                       | 功能                  |
| ---------------------------------------------------------------------------------------- | ------------------- |
| `HashTable *ht_create(int cap)` / `ht_free`                                              | 拉链法哈希表              |
| `void ht_put(HashTable *h, const char *key, int value)`                                  | 插入/追加（支持重名多 value）  |
| `int ht_get(HashTable *h, const char *key, int *out, int max)`                           | 精确查找，均摊 O(1)        |
| `int ht_remove(HashTable *h, const char *key, int value)`                                | 删除，O(1) 均摊          |
| `void ht_rehash(HashTable *h)`                                                           | 负载因子 > 0.75 时扩容 2 倍 |
| `Trie *trie_create()` / `trie_insert(t, key, id)` / `trie_prefix_search(t, prefix, out)` | 前缀搜索                |

**验收**：10 万 key 与线性扫描耗时对比；删除后再查不命中；重名返回全部。

### M7 倒排索引与全文检索 `include/index.h` + `src/core/index.c` / `text_search.c`（成员 B）

| 函数                                                                 | 功能                      |
| ------------------------------------------------------------------ | ----------------------- |
| `InvertedIndex *ii_create()` / `ii_free`                           | 倒排索引（词项 → posting list） |
| `void ii_tokenize(const char *text, TokenList *out)`               | 中文 bigram 分词 + 英文单词切分   |
| `void ii_add_doc(InvertedIndex *ii, int doc_id, const char *text)` | 建索引（支持动态新增）             |
| `void ii_remove_doc(InvertedIndex *ii, int doc_id)`                | 删除文档并清理 posting list    |
| `int ii_query_and(ii, kws, nkw, PostingList *out)`                 | 多关键字求交                  |
| `int ii_query_or(ii, kws, nkw, PostingList *out)`                  | 多关键字求并                  |
| `int ii_refine(PostingList *cur, ii, kw)`                          | 结果中继续查询                 |
| `int ii_rank(ii, PostingList *pl, ...)`                            | TF-IDF/BM25 相关性打分排序     |

**验收**：与 `strstr` 暴力扫描的结果集合对拍；文档增删后索引一致；查询耗时随文档数不呈线性增长。

### M8 无损压缩 `include/compress.h` + `src/core/compress.c`（成员 B）

| 函数                                                                                                                             | 功能                            |
| ------------------------------------------------------------------------------------------------------------------------------ | ----------------------------- |
| `HuffTree *huff_build(const unsigned char *data, size_t n)`                                                                    | 统计频率 + 最小堆建 Huffman 树 + 生成编码表 |
| `int huff_encode(const HuffTree *t, const unsigned char *in, size_t n, unsigned char **out, size_t *out_n, size_t *bit_len)`   | 位流写入压缩                        |
| `int huff_decode(const HuffTree *t, const unsigned char *in, size_t in_n, size_t bit_len, unsigned char **out, size_t *out_n)` | 解压还原                          |
| `int lz77_compress(...)` / `int lz77_decompress(...)`                                                                          | 第二种无损算法（可选，做对比）               |

**验收**：在中文/英文/重复文本上压缩再解压逐字节一致；空输入、单字符边界正确；与 zlib 的压缩率/耗时做对比表。

### M9 场所查询 `include/nearby.h` + `src/core/nearby.c`（成员 A，依赖 M3）

| 函数                                                                                                                | 功能                                               |
| ----------------------------------------------------------------------------------------------------------------- | ------------------------------------------------ |
| `int nearby_query(const Graph *g, int src, int category, double radius, int hour, NearbyResult *out, int *n_out)` | 一次 Dijkstra 得全图路径距离 → 类别过滤 → 路径距离升序取半径内结果（用堆或排序） |
| `int nearby_by_category_name(const Graph *g, int src, const char *cat_name, ...)`                                 | 按类别名称查找（走类别哈希/倒排索引）                              |

**验收**：构造"直线近但图上绕路远"的样例，验证结果按**路径距离**而非欧氏距离排序。

### 必须能口头讲清的内容（不只代码）

- 每个结构的操作复杂度、内存布局、边界与失败返回值；
- 为什么选它、对比其他方案（全排序/线性扫描/Floyd/单层图）的优劣；
- 对拍方法与测试结论——答辩被问到时能当场画图解释。

---

## 二、可以交给 AI 做（需自己审核 + 能跑通 + 能解释）

| 类别      | 交给 AI 的具体内容                                                                  | 你的验收动作                                              |
| ------- | ---------------------------------------------------------------------------- | --------------------------------------------------- |
| 工程脚手架   | `CMakeLists.txt`、Qt 工程模板、`.ui` 界面布局、信号槽连接、菜单/表格/列表/表单控件代码                    | 能在自己电脑编译通过、点一遍全流程                                   |
| 数据层     | SQLite 建表 SQL、CRUD 封装、批量导入工具、数据规模生成脚本（生成 200 个景区/校园）                         | 按第 9 页指标抽查计数；导入后能查询                                 |
| 解析与胶水   | cJSON / tinyxml2 读 JSON/OSM 数据的代码                                            | 字段映射正确、异常数据不崩                                       |
| 地图与可视化  | QPainter 绘制顶点、边、颜色图例、路径高亮、缩放拖拽代码                                             | 路径高亮与算法返回序列一致                                       |
| AIGC 接入 | HTTP 请求封装、JSON 拼装、图片上传、失败重试与本地动画降级                                           | 真能生成/降级播放；密钥不入库                                     |
| 辅助工具    | 测试数据生成器、`clock()` 计时框架、对拍脚本、对比图表绘制（Excel/matplotlib）                         | 数据是自己脚本跑出来的，可复现                                     |
| 文档工作    | README、需求/设计/测试文档初稿、排版、PPT、软件工程模板填写                                          | **算法说明与实验结论必须自己改写**，数据不能编造                          |
| 大模型对比实验 | 让 2~3 个大模型分别写同一算法（如 Dijkstra、Top-K、Huffman），放入 `experiments/ai_models/` 单独目录 | 按 PPT 要求对比**正确率、代码质量、性能、所需提示词能力**；这些代码只作对比，不混入正式算法库 |
| 调试辅助    | 让 AI 解释报错、建议边界用例、review 自己写的核心代码                                             | 自己判断对错，改完能讲清为什么改                                    |

---

## 三、灰色地带怎么把握

| 情形                                                       | 结论                                    |
| -------------------------------------------------------- | ------------------------------------- |
| 核心算法自己写，AI 帮忙查 bug / 补边界条件                               | **允许**，但改动必须自己理解并复测                   |
| AI 写了核心算法，自己读懂后重写一遍并加上自己的设计                              | **允许**，建议自己重敲，保留 commit 记录            |
| AI 直接写核心算法代码，原样复制提交                                      | **不允许**：违反"自己设计的数据结构、自己编程实现"，答辩讲不清必失分 |
| 用 STL/Boost 的 `sort/priority_queue/unordered_map` 替代自研结构 | **不要**：核心模块会被认为不是自己实现                 |
| AI 生成表格/图表/测试数据                                          | **允许**，但报告中的数字必须来自真实运行，能复现            |

---

## 四、提交前自检清单

- [ ] 核心算法全部位于 `source_code/src/core/`，为纯 C 手写，无现成库调用（除对比实验目录）；
- [ ] 每个模块有对拍测试与性能数据，能复现 PPT 要求的 7 组对比实验；
- [ ] 多用户登录、200/20/50/200/10 数据规模逐项可演示；
- [ ] 大模型对比实验目录与结论独立成章，说明用了哪些模型、结果差异、需要什么能力；
- [ ] 任意挑一个函数，能当场讲清数据结构、复杂度、边界与改进思路。
