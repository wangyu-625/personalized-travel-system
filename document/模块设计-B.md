# 模块设计说明 · B（哈希 / 倒排索引 / 文本检索 / Top-K / TSP 精确解 / 数据导入）

> 对应任务书：`document/分工清单/B-哈希-检索-TopK.md`（v9.0）
> 分支：`feature/algo-index`；接口契约：`source_code/include/{index.h, text_search.h, topk.h, tsp_exact.h}`（W1 冻结签名，未改动）
> 本文覆盖 B1–B10：结构设计、关键算法与正确性说明、复杂度分析、与暴力基线对拍的实测数据、已知限制与改进方向。B11（校 2 篇文档）待 C 的初稿合入后补。

---

## 0. 交付清单与提交记录

| 编号 | 内容 | 文件 | 分支提交 |
|---|---|---|---|
| B1 | 拉链哈希表 + 动态扩容 | `src/core/index.c`、`tests/test_hash.c` | 既有提交 `feat(index): 拉链哈希表与动态扩容` |
| B2 | 中文 bigram 切词 + 倒排索引 + 多关键字候选 | `src/core/index.c` | `feat(index): 倒排索引与多关键字候选` |
| B3 | 手写 KMP/BM + 全文检索 `ts_query` / `ts_refine` | `src/core/text_search.c` | `feat(search): 手写 KMP/BM 与全文检索` |
| B4 | 最小堆 Top-K + 动态增量更新 | `src/core/topk.c`、`tests/test_topk.c` | `feat(topk): 最小堆 Top-K 与增量更新` |
| B5 | TSP 回溯/分支限界精确解（n ≤ 8） | `src/core/tsp_exact.c`、`tests/test_tsp_exact.c` | `feat(tsp): 回溯/分支限界精确解（n≤8）` |
| B6 | 对拍与边界测试（哈希/倒排/BM/KMP/Top-K/TSP/长文本） | `tests/test_hash.c`、`tests/test_index.c`、`tests/test_topk.c`、`tests/test_tsp_exact.c` | `test(index): 边界用例与暴力实现对拍` |
| B7 | 暴力基线（qsort 全排序、strstr 逐篇扫描） | `experiments/baseline/sort_scan.c` | `test(baseline): qsort 全排序与 strstr 线性扫描对照实现` |
| B8 | 本设计说明 | `document/模块设计-B.md` | `docs(design): 索引与检索模块设计说明` |
| B9 | cJSON + SQLite 批量导入工具（三道校验、分文件事务） | `src/data_import/import_to_sqlite.c` | `feat(import): cJSON 批量导入与三道校验` |
| B10 | 规模断言脚本（200/20/50/10/200/10/50） | `tools/check_scale.py` | `test(scale): 规模断言脚本` |
| B11 | 帮 C 校「功能需求与分析」「测试情况」两篇 | `document/` 对应章节 | 待 C 初稿进入分支后执行 |

核心算法红线自查：B 负责的 5 块算法（K3 哈希、K4 倒排、K5 KMP/BM、K1 Top-K、K9 精确解）全部手写，**未使用** `std::unordered_map/map/set/sort`、`qsort`（业务路径）、`strstr/memmem`（业务路径）、SQL `LIKE`、全排列退化或求解库；`qsort` / `strstr` 只出现在测试对拍与 `experiments/baseline/` 中，且文件头已标注“仅对照，不进业务”。

---

## 1. 模块总览与数据流

```
data/raw/site_*.json ──(B9 import_to_sqlite)──> SQLite: sites / vertices / edges
data/seed/users.json ─(B9)─> users       data/seed/diaries.json ─(B9)─> diaries / diary_ratings

日记正文 / 标题 ──(B2 ii_add_doc)──> InvertedIndex(term -> posting(docid,tf) + 正文副本)
用户关键词 ──(B3 ts_query)──> ii_candidates 取候选 ──> KMP 正文复核计命中 ──> 小顶堆取前 k
                               ts_refine 在结果集上继续过滤

推荐分数/热度/评分 ──(B4 topk_select / topk_update)──> 容量 k 最小堆 ──> 降序 Top-K
距离矩阵 mat（C 的 build_distance_matrix）──(B5 tsp_branch_bound)──> 最优访问顺序 + 长度 + 扩展节点数
```

| 模块 | 数据结构 | 关键操作 | 时间 / 空间 |
|---|---|---|---|
| 哈希表 | 桶数组 + 单链表（拉链法） | put/get/remove，负载因子 >0.75 翻倍 rehash | 均摊 O(1) / O(n) |
| 倒排索引 | 哈希词典 `term→TermEntry{df, Posting*}`，`Posting{doc_slot,tf}`，`doc_map` 及正文副本 | 切词入索引、删文档、AND/OR 候选 | 查询 O(Σ df 命中) / O(文档数·词数) |
| 全文检索 | lps 前缀表、BM 256 项坏字符表、容量 k 小顶堆 | ts_query / ts_refine | 候选 O(c·m) 确认 + O(c log k) |
| Top-K | 容量 k 的二叉最小堆（堆顶 = 当前保留的最差项） | replace_root、sift_up/down | O(n log k) / O(k) |
| TSP 精确解 | 位掩码状态 `(mask, cur)` + 递归栈 + 下界剪枝 | DFS 分支限界 | 最坏 O(n!)，下界剪枝后实际节点大减（见 §5） |
| 导入工具 | cJSON 树 + SQLite 预处理语句 | 每文件事务、逐行校验跳过 | O(行数) |

---

## 2. 哈希表与倒排索引（B1 / B2，`src/core/index.c`）

### 2.1 拉链哈希表（B1 回顾）

```
buckets[0..cap-1]
   │
   ├─ bucket i ─> Node{key="银杏大道", value=7} ─> Node{key="银杏大道", value=12} ─> NULL   （允许同名多值）
```

- **哈希函数**：手写 `djb2`（`h = 5381; h = h*33 ^ c`），对 UTF-8 字节逐个计算，不使用任何库哈希。
- **冲突处理**：拉链法，桶内单链表；同一 key 可挂多个 value，`ht_get` 返回全部命中（最多 `max` 个，防越界）。
- **动态扩容**：当 `size * 4 > cap * 3`（负载因子 0.75）时 `cap *= 2`，**新建桶数组后重新挂链再释放旧桶**（不就地修改），全部节点迁移完成后 `ht_get` 结果与扩容前一致。
- **复杂度**：负载因子 ≤ 0.75 时链长期望 ≤ 1，`ht_put/ht_get/ht_remove` 均摊 O(1)；最坏情况（大量同桶冲突）退化为 O(n)（链长）。扩容单次 O(n)，均摊到每次插入仍是 O(1)。
- **用途**：`ii.dict`（词项 → TermEntry 下标）、`ii.doc_map`（docid 十进制串 → docs 槽位下标）；C 的日记名称精确查询同样直接复用本哈希表。

### 2.2 中文为什么用 bigram（二元切分）

中文没有天然空格，词边界不显式；若依赖词典分词，面对景区名、店名、新词（未登录词）容易切错，且需要携带大词典。**相邻两字 bigram** 的取舍：

1. 切分规则极简且确定：任意连续汉字串 `c1 c2 ... ck` 切为 `c1c2, c2c3, ..., c(k-1)ck`。例如 `旅游攻略 → 旅游 / 游攻 / 攻略`。
2. 召回高：任何长度 ≥2 的中文子串出现时，它的所有内部 bigram 必然同时出现在同一段连续汉字串里；因此"候选集 ∩"不会漏掉真正命中的文档。
3. 代价是**拼字误命中**：文档 `银杏，杏大，大道` 的 bigram 包含 `银杏/杏大/大道`，但正文并没有连续短语"银杏大道"。解决方式不是加强切词，而是"倒排只缩候选，**由 KMP 在正文上做最终确认**"（§3.3），两层分工明确。
4. 词表膨胀可控：中文常用字约 6000，常见 bigram 量级远小于词典所有词；每个 posting 带 `tf`，也自然支持后续 TF-IDF 改进。

**切词规则（`ii_tokenize`）**：
- 连续 **ASCII 字母/数字** 组成一个英文/数字词，统一转小写；其他符号、空白、标点作分隔符（`Hello, World! → hello / world`）。
- 连续 **CJK 宽字符**（汉字、假名、谚文等，U+2E80 起且排除全角/CJK 标点 U+3000–303F、U+FF00–FF65）按相邻两字切 bigram；被标点/空白/英文/数字打断时不跨段组词（`银杏，大道 → 银杏 / 大道`）。
- 连续汉字串长度恰为 1 时输出该单字（供单字名称查询）；空串、纯标点输出 0 个词。
- 非法/被截断的 UTF-8 字节按单个分隔字节跳过，不越界读（`truncated utf8 tolerated` 用例）。

### 2.3 倒排索引结构

```
InvertedIndex
 ├─ dict: HashMap  term -----> terms[] 下标
 ├─ terms[]: TermEntry{ char *term; int df; Posting *posts; }   （term==NULL 的空洞可复用）
 │        └─ posts ─> Posting{doc_slot, tf} ─> Posting{doc_slot, tf} ─> ...
 ├─ doc_map: HashMap  docid ─> docs[] 下标
 ├─ docs[]: DocEntry{docid, char *text, text_len, doc_tokens, active}
 └─ 查询暂存区 cnt_kw/cnt_sub + touched_kw/touched_sub（单次查询按 touched 清零）
```

- 同一词在一篇文档里**只保留一个 posting**，重复出现只累加 `tf`；`df` = posting 链表长度。`doc_tokens` 记录切词数（留给 TF-IDF 的文档长度先验）。
- `ii_add_doc`：正文 `malloc` 副本保存（供 KMP 复核）→ 切词 → 逐词插入 posting。若 `docid` 已存在，先 `ii_remove_doc` 再重建，保证"覆盖更新"不残留旧词。
- `ii_add_term`：用于标签/类别这类**整词**（如 `"食堂"`），不经过 bigram 切分；若 docid 尚未登记会创建无正文条目（`ii_doc_text` 返回 `""`，docid 不存在返回 `NULL`）。
- 内存所有权全部在 `InvertedIndex` 内：`ii_free` 释放所有 term 字符串、posting、正文副本、哈希表与暂存区。

### 2.4 删除文档：为什么这样删

`ii_remove_doc(docid)` 采用**遍历词表摘 posting**：扫描 `terms[]`，在每个非空词条的 posting 链中摘掉 `doc_slot` 对应的节点并 `df--`；`df` 归零的词条立即从词典移除、释放字符串并回收槽位。随后从 `doc_map` 删除 docid、释放正文副本并回收文档槽位。

- 复杂度：O(T + 平均链长)，T 为当前词条数；文档 50 篇量级时一次删除耗时可忽略。
- 取舍：若在每个 term 里维护"该文档的词表"或额外建立 `doc→terms` 反向表，可以把删除降到 O(文档词数)，但每次插入要多写一份内存。当前选择结构更简单、无冗余指针；**改进方向**是在 DocEntry 里记录切词后的 term 下标数组（查询时不需要，仅删除时用）。
- 正确性：删除会把该文档在所有词条里的 posting 全部摘除，词条空则回收，因此删除后不会被 `ii_candidates` 命中；同 docid 重新 `ii_add_doc` 走的是覆盖重建路径，不会出现旧 posting 残留（测试 `re-add doc1 new content`、`overwrite keeps single posting` 覆盖）。
- 槽位复用：文档槽位（`free_docs`）和词条槽位（`free_terms`）都压栈复用，反复增删不会让数组无限膨胀。

### 2.5 多关键字候选：AND / OR 与"整词自动拆 bigram"

`ii_candidates(ii, terms, n_terms, op_and, out_ids, max)` 只做集合运算，不打分不排序：

对每个输入关键词 `t`：
1. 归一化（去首尾空白、ASCII 转小写）。
2. **若 `t` 本身就在词典中**（例如 `"食堂"` 作为 bigram 已入索引，或 `ii_add_term` 登记的整词 `"游客中心"`）：直接取该词 posting 覆盖的文档槽位集合。
3. **否则**把 `t` 交给 `ii_tokenize` 拆成 k 个子词（例如 `"银杏大道" → 银杏 / 杏大 / 大道`）：
   - k = 0（纯标点/空白）→ 该关键词候选为空集；
   - k = 1 → 等价于查该子词；
   - k > 1 → 对 k 个子词 posting **求交**（k 个子词必须全部出现在同一文档里），作为该关键词的候选集。
4. 用暂存计数数组 `cnt_kw[doc_slot]` 累计每个关键词命中的次数：`op_and=1` 时保留 `计数 == 有效关键词数` 的文档，`op_and=0` 时保留 `计数 >= 1` 的文档。

- 有效关键词数 `n_kw` 只统计归一化后非空的关键词；全空查询返回 0。
- 计数数组不每次 `calloc(doc_n)`：暂存区只增不缩，每轮把 `touched_kw` 列出的槽位清零，因此单次查询只与访问到的 posting 数量有关（不随总文档数线性清零）。
- 输出最多写 `max` 条（不会越界写），并**按 docid 升序**输出仅为结果确定，不代表相关性排序；若命中的槽位数超过 `max`，只返回前 `max` 条。
- 实测（`test_index`）：3 篇手工文本中 `"食堂"` AND → `{1,2}`、`"图书馆"+"食堂"` AND → `{2}` / OR → `{1,2}`；120 篇压力测试删偶数 id 后，5 个词的全部单词/词对 AND/OR 结果与朴素数组扫描逐项一致。
- 复杂度：设各关键词解析出的子词 posting 覆盖次数为 P，则候选阶段 O(P + 槽位数)，暂存区空间 O(文档槽位数 + 关键词数)；不存在"全表扫描文档正文"。

---

## 3. 手写 KMP / BM 与全文检索（B3，`src/core/text_search.c`）

### 3.1 KMP：`lps` 数组与匹配

`lps[i]` 定义为模式串前缀 `pat[0..i]` 的**最长相等真前缀/真后缀**长度。

构造（O(m)）：

```
lps[0] = 0
len = 0
for i = 1 .. m-1:
    while len > 0 and pat[i] != pat[len]: len = lps[len-1]
    if pat[i] == pat[len]: len = len + 1
    lps[i] = len
```

匹配（O(n + m)）：

```
j = 0
for i = 0 .. n-1:
    while j > 0 and text[i] != pat[j]: j = lps[j-1]   # 主串指针 i 永不回退
    if text[i] == pat[j]: j = j + 1
    if j == m:
        record(i - m + 1); count = count + 1
        j = lps[j - 1]                                 # 允许重叠命中（"aaaa" 中 "aa" 命中 3 次）
```

- 前缀表保证"失配时已匹配部分的最长后缀 = 前缀"可以复用，主串不回退 → 最坏 O(n + m)；`max` 只限制写出的位置个数，返回值始终是真实命中次数。
- 空模式、模式长于文本直接返回 0；单字符、全同字符（KMP 退化用例）不崩。
- `ts_query` 内部把每个关键词的 `lps` **预先算好一次**，对多个候选文档复用 `kmp_count_pre`，避免每篇候选重复建表。

### 3.2 BM：256 项坏字符表

```
bc[c] = 模式中字符 c 最右一次出现的下标（未出现为 -1），c ∈ 0..255
i = 0（对齐位置）
while i <= n - m:
    j = m - 1
    while j >= 0 and text[i+j] == pat[j]: j = j - 1
    if j < 0:
        命中 i; i += max(1, m - 1 - bc[text[i+m-1]])   # 命中后至少右移 1，保证重叠命中
    else:
        坏字符 c = text[i+j]; i += max(1, j - bc[c])
```

- 失配发生在模式第 `j` 位，说明 `pat[j]` 处字符对不上；`bc[c]` 给出 `c` 最右可对齐位置，移位 `j - bc[c]` 不会漏解。
- 最好 O(n/m)（字符集大、模式长时跳跃大）；**仅坏字符规则**的最坏情况为 O(n·m)（如 `text="aaaaaa"`, `pat="baaaaa"` 类构造）；完整线性最坏界需加入好后缀规则，本实现按任务书只要求坏字符表，报告对比时按"平均次线性"表述。
- 测试：`kmp_find`、`bm_find` 与朴素匹配在 1000 组随机串（字母表 `ab` 与 `abcde123`，长度 0..60，模式 1..5）上命中位置与次数逐一一致，并与 `strstr` 循环计次交叉验证（`strstr` 仅测试里用）。

### 3.3 `ts_query`：倒排缩候选 + KMP 确认 + 小顶堆取前 k

```
ncand = ii_candidates(ii, terms, n_terms, op_and, cand, ii_doc_count(ii))
对每个候选 docid:
    text = ii_doc_text(docid)
    for each 非空 term:
        hits_t = KMP 统计 term 在 text 中的重叠命中次数（ASCII 大小写不敏感）
        if hits_t == 0 and op_and: 丢弃该文档
        hits += hits_t
    if 通过 and hits > 0: 插入容量 k 的小顶堆（键：hits 大优先，同分 docid 小优先）
弹出堆顶得到"当前最差"，逆序写回 out_ids/out_hits → 命中降序、同分 docid 升序
```

- **为什么候选还要再确认**：`银杏大道` 的 bigram 候选会包含文档 901 `"银杏，杏大，大道"`（三个 bigram 都在，但正文没有连续短语）。KMP 在正文上匹配 0 次，因此被过滤；测试断言 `ii_candidates` 能查到 901，而 `ts_query` 不包含 901。
- **打分策略**：按"关键词重叠命中次数之和"降序，同分按 docid 升序；不引入 TF-IDF（任务书明确将其放在改进意见）。多关键词 AND 要求每个关键词都真实命中；OR 只要任意关键词命中即可，命中数为各词命中数之和。
- **大小写**：入索引时英文已转小写，确认阶段对含 ASCII 字母的关键词/正文做小写化后再 KMP（纯中文查询直接跳过小写化扫描）。
- **复杂度**：候选阶段 O(候选相关 posting)，确认阶段 O(c · (|text| + m))（lps 复用后每篇只需一次线性扫描），堆选择 O(c log k)、空间 O(k)。当关键词具有选择性时 c ≪ 文档总数，相对逐篇 `strstr` 全扫描 O(D·L) 有优势（§3.5 实测）。
- 边界：`k<=0` 返回 0；`k` 大于候选数时返回实际条数；空词/纯标点查询返回 0。

### 3.4 `ts_refine`：在结果中继续查询

对 `cur_ids` 中的每个 docid，取正文并用 KMP 判断是否含 `term`，保留者按原顺序写入 `out_ids`，返回保留条数。保持输入排序（即上一次检索的相关性顺序），复杂度 O(cur_n · L)，`term` 为空直接返回 0。

### 3.5 对比数据：倒排 + KMP vs 逐篇 `strstr`（`strstr` 只作基线）

环境：Windows x64，MinGW-w64 gcc 8.1，`-O2`；中文 UTF-8；每次取前 10 条。

| 语料 | 文档数 | 含关键词文档数 | `ts_query`（倒排+KMP） | 逐篇 `strstr` 全扫描（B7 基线） | 加速比 |
|---|---|---|---|---|---|
| 短日记（对拍语料） | 53 | 约 30 | 0.017 ms/query | 0.003 ms/query（B7 脚本 0.0036） | 0.18x |
| 常规长度日记，关键词出现在约 2% 文档 | 500 | 10 | 0.025 ms/query | 0.085 ms/query | 3.4x |
| 同上 | 2000 | 40 | 0.083 ms/query | 0.333 ms/query | 4.0x |
| 同上 | 5000 | 100 | 0.200 ms/query | 0.720 ms/query | 3.6x |

**结果解读（如实记录）**：
- 50 余篇、每篇仅 30 字左右的极短文本，全库只有约 1.6 KB，`strstr` 在缓存内高度优化（SIMD 两路匹配）非常快，而 `ts_query` 有固定开销（关键词拆 bigram、候选收集、每候选 KMP 确认），因此小语料下暴力基线反而更快——**倒排索引不是在小数据上赢常数，而是在数据规模和选择性上赢复杂度**。
- 当关键词是具体景点名（只出现在约 2% 的日记里）时，倒排只需复核候选文档，而 `strstr` 必须扫全部文档；500→5000 篇时 `ts_query` 快 3.4–4.2 倍，且全扫描耗时随文档数近似线性增长。
- 候选查询的规模对照（稀有词，100 篇 vs 1000 篇，各 20000 次）：均为约 0.001 ms/query（总耗时约 14–25 ms，处于计时噪声内），说明候选阶段只与 posting 命中数相关，**不随总文档数线性增长**；若查询词极常见（df 接近 D），候选集接近全库，此时复杂度回到与 `strstr` 同阶甚至因逐字节 KMP 常数更大而落后，这是 bigram 倒排 + KMP 确认方案的固有特性，改进方向见 §9。
- 与 SQL `LIKE '%kw%'` 相比：`LIKE` 每次全表扫描、无法利用词项索引、无法在数据库层按命中次数排序，且不满足课程"禁止用 SQL LIKE 做检索"的红线；本模块把索引构建在内存、支持增量 `ii_add_doc/ii_remove_doc`，排序由手写小顶堆完成。

---

## 4. Top-K 部分排序与动态增量（B4，`src/core/topk.c`）

### 4.1 最小堆布局与不变量

- 容量 `k` 的数组，**堆顶 `heap[0]` 是"当前保留的前 k 名里最差的一个"**。定义比较器：
  - 更好：`score` 大者优先；分数相等时 `id` 小者优先（任务书约定）。
  - 最小堆序：父节点"不优于"子节点，即 `rank_before(parent, child)`：分数小者更靠上，同分时 id 大者更靠上。
- `topk_select(score, ids, n, k, out)`：
  1. 遍历 n 个元素；堆未满（`hn < k`）直接放到末尾并 `sift_up`；
  2. 堆满后仅当新元素**优于堆顶**才 `replace_root`：`heap[0] = cur; sift_down`；否则丢弃（当前保留的 k 个已经都比它好，它不可能进前 k）；
  3. 结束后反复"取堆顶（当前最差）放到结果尾部并 sift_down 剩余堆"，逆序得到从好到差的降序输出。
- 边界：`k<=0`、`n<=0` 返回 0；`k>n` 截为 n 返回 n 条；`ids==NULL` 时用数组下标当 id；分数相等严格按 id 升序。
- 复杂度：每个元素最多一次 `sift_up/sift_down` O(log k)，总时间 **O(n log k)**，额外空间 **O(k)**；没有对 n 个元素整体排序。`out` 的写入顺序即最终名次，不需要二次排序。

### 4.2 动态增量 `topk_update`

`heap` 由调用方维护容量 k 的最小堆与 `*filled`。插入 `(id, score)`：
- 堆未满：放到 `heap[*filled]`、`sift_up`，`*filled++`，返回 1；
- 已满：仅当新元素优于堆顶（分数更高，或同分且 id 更小）时替换堆顶并 `sift_down`，返回 1；否则不改堆、返回 0。

**正确性（为什么不用重算全表）**：设旧数据集合 S 的前 k 名集合为 T（|T|=k），新来一个元素 x。新集合 S∪{x} 的前 k 名只能从 T∪{x} 中产生：若 y ∉ T 且 y ≠ x，则 S 中至少有 k 个元素优于 y，加入 x 后仍至少有 k 个优于 y，因此 y 不可能进入新前 k。T 中只有最差者（堆顶）可能被 x 挤出，所以只需比较 x 与堆顶并替换，单次 O(log k)，不重算历史数据（任务书"数据动态变化时只换堆顶"）。测试：先填满 k=10，再连续 500 次更新，每 50 步把堆内 10 条排序后与全部已见元素的 `qsort` 前 10 逐项一致；并验证更差分数返回 0 且堆数组逐字节不变、同分时 id 更小者才替换。

### 4.3 与 A 的 `heap.h` 的依赖说明

任务书约定 B4 复用 A 的手写堆（`heap.h`）。截至本分支提交时，`origin/feature/algo-graph` 尚未推送 `heap.h/heap.c`（main 仅有 `types.h` 与 C 的 4 个头存根）。为了不阻塞 W5，`topk.c` 按冻结契约的"容量受限最小堆 + sift_up/sift_down/replace_root"语义**内联了同构的静态堆函数**（`static`，不对外暴露第二套堆接口），仍满足"手写最小堆、O(n log k)、不全排序"的考查要求。A 的 `heap.h` 合入后，可直接把这 3 个 `static` 辅助替换为 `heap_*` 调用；需要注意 A 的 `HeapNode` 只有 `(id, key)` 且比较键仅 `key`，要实现"同分 id 小优先"需要在包装层做二级比较或给 `heap` 增加比较规则（已在接口验收时向 A 提出）。当前实现与对外行为不变。

### 4.4 实测对比（`tests/test_topk.c`，-O2）

| n | k | 手写最小堆 `topk_select` | `qsort` 全排序取前 10（B7 基线） | 加速比 |
|---|---|---|---|---|
| 10,000 | 10 | 0.040 ms/call | 3.500 ms/call | **87.5x** |
| 100,000 | 10 | 0.367 ms/call | 43.800 ms/call | **119.5x** |

正确性对拍：10,000 个随机分数（刻意只有 1000 个分数档、大量同分）在 `k=1/10/100/500` 与 `qsort` 全排前 k 名完全一致；全同分时严格取 id 最小的 k 个并按 id 升序。

---

## 5. TSP 精确解：回溯 / 分支限界（B5，`src/core/tsp_exact.c`）

### 5.1 状态与递归框架

- 输入：n×n 行主序矩阵 `mat`（允许非对称，来自 C 的 `build_distance_matrix`，本模块只读不建图）；固定起点 0，枚举其余未访问点的访问顺序，回到 0 闭合。
- 状态：`(mask, cur)`，`mask` 为已访问顶点位掩码（含 bit0 与当前点），`cur` 为当前所在点；递归参数还携带当前已走路径长度 `cost`、路径栈 `cur_order[0..depth-1]`。
- `n > 8`、`mat == NULL`、`n <= 0`、矩阵元素为负或 NaN 时直接返回 `<0`；`n == 1` 返回 `order={0}, len=0`。
- `out_nodes` 每次进入递归（含被剪枝的状态）计 1；全局计数超过 **5,000,000** 时置 `stopped=1` 立即停止并返回当前最优（对 n≤8 实际最大仅数百，保护用于防御性编程）。

### 5.2 下界 `lb` 的构造与"为什么是下界"

在状态 `(mask, cur)` 时，设剩余未访问点集合 `S = {v ≥ 1 | mask 不含 v}`：

1. 当前点 `cur` 必须再走一条出边，去向只能是 `S` 中某点或终点 0：记
   `m_cur = min{ mat[cur][u] : u ∈ S ∪ {0}, u ≠ cur }`。
2. 每个未访问点 `v ∈ S` 之后也必须离开一次，去向只能是其余未访问点或终点 0：记
   `m_v = min{ mat[v][u] : u ∈ (S \ {v}) ∪ {0} }`。
3. 定义 `lb = m_cur + Σ_{v∈S} m_v`。

**为什么 ≤ 任何合法完成路径的剩余长度**：任何一条从 `cur` 出发、恰好访问 S 中所有点一次并回到 0 的路径，恰好包含 `|S|+1` 条边；对每个顶点 `x ∈ S ∪ {cur}` 取它在这条路径中的那条出边，其终点必在允许集合中，因此该边权 ≥ 对应的 `m_x`。把这些不等式逐一相加，得到合法路径剩余长度 ≥ lb。该松弛**允许子回路**（例如 1→2→1 的闭环被允许），也**忽略了入度约束**，所以只会取下界、不会高估，用于 `cost + lb >= best` 剪枝是安全的（对称、非对称矩阵都成立）。当 `S` 为空（`mask` 全满）时 `lb = mat[cur][0]` 恰为闭合边，直接更新最优解，无需再用下界。

### 5.3 剪枝、初始上界与搜索顺序

- **初始上界**：先用最近邻法从 0 构造一条可行回路作为 `best`，避免 DFS 从无穷大上界开始。最近邻贪心与最优解差距可能较大（实测对称欧氏矩阵平均差 2.6%–7.4%），但作为上界足够立刻开始剪枝。
- **剪枝条件**：计算 `lb` 后若 `cost + lb >= best` 直接返回；枚举下一个未访问点时若 `cost + w(cur,v) >= best` 也跳过。
- **搜索顺序**：候选点按 `cur → v` 边权升序插入排序后依次尝试（n≤8，插入排序开销可忽略），先走短边使 `best` 更快下降，提升剪枝率。
- **闭合**：`mask` 全满时 `total = cost + mat[cur][0]`，若优于 `best` 则记录 `cur_order` 副本为 `best_order`。
- **正确性**：剪枝只在"当前已走长度 + 合法下界 ≥ 已知可行上界"时进行，不会剪掉更优解；全部最优解被访问后返回全局最优。

### 5.4 对拍与规模测试结果（-O2）

1. **与全排列精确对拍**：n = 5、6、7 各 40 组随机矩阵（一半对称、一半非对称，边权为 1..100 整数），与测试内置的固定起点 0 全排列暴力基线比较，最优长度误差 `< 1e-9`，且返回 `order` 始终是合法排列并满足 `tour_len(order) == out_len`。
2. **近似关系**：20 组 n=8 随机对称欧氏矩阵，满足 `分支限界精确解 ≤ 2-opt ≤ 最近邻`，单次求解均远小于 2 s（实测亚毫秒级）。
3. **边界**：n=9 的合法 9×9 矩阵直接返回 `<0`；n=0、负数 n、`mat=NULL`、负边权均拒绝；n=1、n=2、单位正方形最优长度 4 的解析解正确；`order/out_len/out_nodes` 可传 `NULL`。

**节点扩展数（20 组随机非对称矩阵的平均/最大，含时间）**：

| n | 平均扩展节点 | 最大扩展节点 | 平均耗时 | 最大耗时 | 全排列叶子数 (n−1)! |
|---|---|---|---|---|---|
| 4 | 9.1 | 14 | 1.45 us | 2.80 us | 6 |
| 5 | 19.4 | 33 | 3.72 us | 8.50 us | 24 |
| 6 | 39.5 | 89 | 10.16 us | 20.30 us | 120 |
| 7 | 88.5 | 211 | 29.98 us | 61.30 us | 720 |
| 8 | 138.8 | 405 | 50.16 us | 140.40 us | 5040 |

节点数随 n 增长平滑，n=8 平均扩展约 139 个状态（最大 405），远小于全排列的 5040 个叶子，说明下界剪枝确实生效，没有退化成枚举全部排列。

### 5.5 TSP 三方对照表（30 组随机对称欧氏矩阵取平均）

> 说明：全排列基线由测试内置的等效实现给出（A 的 `experiments/baseline/tsp_perm.c` 尚未合入本分支）；最近邻 + 2-opt 列为测试内置参考实现（C 的 `tsp.c` 正式近似解尚未合入本分支），C5 合入后以 C 的正式模块数据替换该列。差距 gap% = `(近似长度 − 精确长度) / 精确长度 × 100%`。

| n | 全排列基线 (us) | 分支限界 (us) | BB 平均节点 | 最近邻 (us) | NN gap% | 最近邻+2-opt (us) | 2-opt gap% |
|---|---|---|---|---|---|---|---|
| 5 | 1.05 | 4.75 | 30.2 | 0.30 | 4.60 | 0.26 | 0.04 |
| 6 | 4.63 | 34.13 | 89.5 | 0.39 | 2.63 | 0.29 | 0.19 |
| 7 | 25.64 | 58.77 | 250.8 | 0.50 | 6.83 | 0.45 | 0.19 |
| 8 | 389.14 | 276.42 | 748.5 | 1.02 | 7.39 | 0.66 | 0.59 |

解读：n≤8 时分支限界把搜索节点从 `(n−1)!` 降到数百量级，n=8 时已比全排列快；但在很小 n 上每个节点要 O(n²) 算下界，常数大于直接 `next_permutation` 的最内层循环，所以 n=5–7 的墙钟时间反而略高于全排列。这说明**分支限界赢在搜索空间（节点数）而非小 n 的常数**；n 继续增大（≥10）全排列不可行，而分支限界/更强的 1-tree 下界才显出决定性优势。因此实现把 n>8 交给 C 的最近邻 + 2-opt（并可用本精确解做 n≤8 的近似比标尺）。

---

## 6. 数据导入工具（B9，`src/data_import/import_to_sqlite.c`）

### 6.1 用法与编译

依赖单文件开源库 cJSON（`cJSON.h/c`）与 SQLite amalgamation（`sqlite3.h/c`）；仓库未内置第三方源码，按课程约定作为工程支撑库由构建环境提供：

```
gcc -std=c11 -O2 -I<sqlite_dir> -I<cjson_dir> \
    source_code/src/data_import/import_to_sqlite.c <cjson_dir>/cJSON.c \
    <sqlite_dir>/sqlite3.c -o build/import_to_sqlite.exe -lm

./build/import_to_sqlite.exe [db_path] [raw_dir] [seed_dir] [schema_file]
# 默认: data/travel.db  data/raw  data/seed
# 第 4 个参数可选；给出则先执行建表 SQL（data/schema.sql），否则假定表已建好
```

本地验证使用 `sqlite-amalgamation-3460100` 与 cJSON master 临时放在 `build/third_party/`（已在 `.gitignore` 的 `build/` 下，不入库）。

### 6.2 导入流程与主键映射

1. 扫描 `raw_dir/site_*.json` 按文件名排序，逐个文件导入：
   - 解析 JSON → 校验顶层 `site_id/name/kind`；
   - `BEGIN IMMEDIATE` → 删该 site 旧 `edges`、旧 `vertices` → `INSERT OR REPLACE` 写 `sites` → 逐顶点校验写入 `vertices` → 逐边校验写入 `edges` → `COMMIT`；
   - 任意 SQL 预编译/写入致命失败或 `COMMIT` 失败则 `ROLLBACK`，该文件标记失败，已跳过的非法行不影响同文件合法行提交。
2. 读取 `seed_dir/users.json` → `users`（单文件一个事务，`INSERT OR REPLACE`）。
3. 读取 `seed_dir/diaries.json` → `diaries` + 其 `ratings` 写入 `diary_ratings`（单文件一个事务，先删该日记旧评分再写入，按 `(diary_id,user_id)` 去重）。

**主键映射**（与 `data/schema.sql` 三处命名一致）：
- `vertices.id = site_id × 1,000,000 + JSON vertices[].id`（全局唯一主键，避免 200 个 site 的局部编号 0..n−1 在主键上冲突）；`vertices.local_vid = JSON vertices[].id`（同 site 内局部编号，`UNIQUE(site_id, local_vid)`）。
- `edges.id = site_id × 1,000,000 + JSON edges[].id`；`edges.from_v / to_v` **引用 `vertices.local_vid`**（与 `schema.sql` 注释一致）。
- `sites.id` 直接取 JSON `site_id`（0..199）。

### 6.3 三道校验（不合格行打印 `文件:行号` 并跳过）

| 校验 | 检查内容 | 告警示例（真实输出） |
|---|---|---|
| ① 边端点存在 | `from_v`/`to_v` 必须在同 site 已通过校验的顶点 id 集合中；顶点自身检查 `id/vtype(0..3)/name/x/y` | `build/tamper_raw/site_000.json:519: 边 id=9999 端点不存在（from_v=0, to_v=99999），校验失败跳过` |
| ② 正权与取值范围 | 边 `length > 0`、`ideal_speed > 0`、`modes ∈ [1,7]`；数值必须有限（拒绝 NaN/Inf） | `build/tamper_raw/site_000.json:520: 边 id=9998 length=-5.000 非法（须 >0），校验失败跳过` |
| ③ 同表唯一键不重复 | 顶点 id、边 id、用户名、日记 id、同日记评分 user_id 不得重复；边另检查 `(from_v,to_v,modes)` 完全相同的重复（**允许**同一对端点存在步行/自行车/电瓶车多条不同 modes 的平行边，这是生成数据与分层交通模型的正常形态） | `build/tamper_raw/site_000.json:521: 边 id=0 在本文件重复，跳过重复行` |

- 行号定位：对 JSON 文本做轻量词法扫描（跳过字符串与转义、统计 `[ {` 深度），定位 `vertices`/`edges`/顶层数组第 idx 个对象元素所在行；即使 JSON 是压缩成一行的也能返回正确行号（如 diaries.json 的告警）。
- 幂等性：`INSERT OR REPLACE` + 导入 site 前先删旧边/旧点（先边后点）+ 日记评分先删后写；对同一库连续执行两次，表行数完全一致（实测两次结果相同：22289 / 74564 / 12 / 50 / 178）。
- 外键：打开 `PRAGMA foreign_keys = ON`；写入前用预编译 `SELECT 1 FROM users/sites WHERE id=?` 预检 `author_id`、`destination_id`、评分 `user_id`，避免外键错误中断整个事务。

### 6.4 实测导入结果

```
./build/import_to_sqlite.exe build/test_travel.db data/raw data/seed data/schema.sql
[import] 发现 200 个 site 文件，开始导入（每文件一个事务）...
[import] 完成：sites=200 vertices=22289 edges=74564 users=12 diaries=50 ratings=178 skipped_rows=0 failed_files=0
[import] 数据库统计： sites=200 vertices=22289 edges=74564 users=12 diaries=50 diary_ratings=178
```

与源 JSON 逐项核对：200 个 site 共 22,289 个顶点、74,564 条边（与 `data/raw/*.json` 求和完全一致；每 site 400 条边、其中部分为不同 modes 的平行边，未误判为重复）；`users=12`、`diaries=50`、`diary_ratings=178` 与 `data/seed/*.json` 一致。

---

## 7. 规模断言脚本（B10，`tools/check_scale.py`）

用法：`python tools/check_scale.py [db_path]`（默认检查仓库根下 `data/travel.db`；以只读 URI 打开）。任一项不满足输出 `[FAIL]` 并以退出码 1 结束；全部满足退出码 0。断言项（PPT 第 9/17/19 页 + 任务书 B10）：

| 指标 | 断言下限 | 实测值（导入后的 200 site 库） |
|---|---|---|
| `sites` 总数 | ≥ 200 | 200 |
| 每个 site 顶点数 `vertices` | ≥ 20 | 最小 106 |
| 每个 site 建筑/景点数（`vtype=1`） | ≥ 20 | 最小 20 |
| 每个 site 服务设施数（`vtype=2`） | ≥ 50 | 最小 52 |
| 每个 site 设施类别数（distinct `category`） | ≥ 10 | 最小 12 |
| 每个 site 有向边数 `edges` | ≥ 200 | 最小 334 |
| `users` 总数 | ≥ 10 | 12 |
| `diaries` 总数 | ≥ 50 | 50 |

附加只读信息：`PRAGMA foreign_key_check` 结果（当前 0 条异常）。自测：复制数据库并 `DELETE FROM sites WHERE id=199` 后再运行，脚本报 `sites 总数: 199（要求 >= 200）` 且退出码为 1；正常库退出码为 0。

---

## 8. 测试情况与复现命令

测试均在本地 Windows x64 + MinGW-w64 gcc 8.1.0、`-std=c11 -O2 -Wall -Wextra -Wpedantic` 下编译通过且业务/测试源码零告警（第三方 sqlite3.c 自带少量未用参数告警不计）。本机未安装 CMake 与 ASan 运行库，故用 gcc 逐文件编译验证等价目标；ASan 泄漏检查需在具备 libasan 的环境补跑（代码路径已逐项核对释放逻辑，所有测试循环运行无崩溃）。

```bash
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Isource_code/include \
    source_code/src/core/index.c tests/test_hash.c -o build/test_hash.exe
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Isource_code/include \
    source_code/src/core/index.c source_code/src/core/text_search.c \
    tests/test_index.c -o build/test_index.exe
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Isource_code/include \
    source_code/src/core/topk.c tests/test_topk.c -o build/test_topk.exe
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -Isource_code/include \
    source_code/src/core/tsp_exact.c tests/test_tsp_exact.c -lm -o build/test_tsp_exact.exe
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic \
    experiments/baseline/sort_scan.c -o build/sort_scan.exe

./build/test_hash.exe
./build/test_index.exe
./build/test_topk.exe
./build/test_tsp_exact.exe
./build/sort_scan.exe
python tools/check_scale.py build/test_travel.db
```

| 测试文件 | 覆盖用例 | 结果 |
|---|---|---|
| `test_hash.c` | 基本增查删、同名 3 值全返回、max 截断、空指针；1 万随机串增/查/删与朴素数组多重集合逐项对拍，小桶（cap=4）强制多次 rehash 后结果不变 | 全部 PASS |
| `test_index.c` | 切词（中英混合/标点/空串/单字/截断 UTF-8）；倒排基本增删、整词类别、覆盖重建、稀疏大 docid、max 截断、空查询；120 篇压力增删与朴素集合对拍；KMP/BM 基本与退化用例、1000 组随机串 vs 朴素+`strstr` 位置次数全一致；`ts_query`/`ts_refine` 与逐篇 `strstr` 暴力实现结果逐条对拍（53 篇语料、AND/OR、k=0/3/10/100、英文大小写、删文档、拼字误命中 901 过滤）；超长正文 >64KB（约 300 KB，命中 20000 次）；纯标点/空白/空词；耗时对比 | 全部 PASS |
| `test_topk.c` | 基本与边界（k=0/k<0/k>n/n=0/全同分/负数/ids=NULL）；10000 随机（大量同分）k=1/10/100/500 vs `qsort` 全排一致；容量 10 堆 500 次增量更新每 50 步与全量前 10 对拍，更差分数不改堆、同分 id 更小才替换；n=1e4/1e5 耗时表 | 全部 PASS |
| `test_tsp_exact.c` | 参数与边界（n=9/0/负、NULL、负权、n=1/2、正方形解析解、可选输出指针）；n=5/6/7 各 40 组对称+非对称随机矩阵 vs 全排列误差 <1e-9；20 组 n=8 满足精确 ≤ 2-opt ≤ NN 且 <2 s；节点数与耗时增长；三方对照表 | 全部 PASS |
| `sort_scan.c`（仅基线） | `qsort` 全排序前 10（n=1e4/1e5）、逐篇 `strstr` 扫描 53 篇语料 | 正常运行 |

---

## 9. 已知限制与改进方向

1. **`topk.c` 内联静态堆**：待 A 的 `heap.h` 合入后替换为 `heap_*` 调用（并处理同分 id 二级比较）；当前不影响复杂度与对外语义。
2. **`ii_remove_doc` O(T)**：可在 `DocEntry` 中增加"该文档切出的 term 下标数组"把删除降为 O(文档词数)；当前日记规模（50 篇、千级词条）无性能问题。
3. **单字中文查询**：连续汉字串只切 bigram，单字词只对"独立成段的一个汉字"建项；单字查询 `"湖"` 不能命中 `"未名湖"`。建议前端要求 ≥2 字（或在改进中额外建 unigram 倒排，代价是词表和后缀膨胀）。
4. **英文检索按整词**：英文按空白/标点切整词小写，`travel` 不能匹配 `traveling` 的子串；如需子串匹配可对英文词加 3-gram 或改用 BM 直接扫候选。
5. **BM 只实现坏字符规则**：最坏 O(n·m)，报告按"平均次线性"描述；可补好后缀规则达到最坏 O(n+m)。当前 `ts_query` 用 KMP（最坏线性）确认，BM 作为已实现的第二种单模式匹配并通过 1000 组随机对拍，可用于报告对比。
6. **检索小语料常数**：见 §3.5，短文本全库很小时 `strstr` 基线可能更快；倒排的优势在候选选择性高/文档规模大时体现。可优化方向：`ii_candidates` 缓存关键词拆词、`docs` 槽位直接放入候选（省 docid→slot 哈希）、大文本优先用 BM 或 SIMD 友好比较。
7. **TSP 分支限界**：n≤8 专用；下界计算每节点 O(n²)，小 n 时墙钟常数高于全排列内层循环但节点数显著减少；更大的 n 需 1-tree/切平面等更强下界与动态规划（Held-Karp O(2^n n²)），超出本任务 n≤8 精确对照范围，n>8 按设计交给 C 的最近邻 + 2-opt。
8. **导入工具依赖外部第三方源码**：cJSON 与 SQLite amalgamation 未入库（课程允许使用的工程支撑库），需在构建环境中提供头文件/源文件；主键偏移 STRIDE=1,000,000 要求单 site 局部顶点/边 id < 1,000,000（当前 400 量级，充裕）。
9. **B11**：C 的「功能需求与分析」「测试情况」初稿尚未进入仓库，待其提交后按本模块真实结果（分支限界 n≤8 精确、n>8 近似、导入 200 site 数据量、规模脚本全绿）核对编号并删改不符句子。

---

## 10. 答辩要点（对应任务书 §6 的 5 个问题）

1. **为什么拉链法 / 0.75 扩容 / 摊销 O(1)**：拉链法实现简单、允许同名多值（日记重名、同词多文档）；负载因子 α=0.75 时链长期望 ≤1，冲突概率与空间折中；扩容翻倍后单次 O(n) 均摊到连续 n 次插入为 O(1)；最坏情况全部 key 落同一桶退化为 O(n)，可通过好的哈希函数（djb2 覆盖字节）与扩容避免。
2. **倒排长什么样 / bigram / AND/OR / 删除**：`term → TermEntry{df, posting(docid,tf) 链表}`；中文无空格用 bigram 保证高召回且免词典，标点/英文边界截断；AND 求计数等于关键词数、OR 计数 ≥1，整词不在词典时自动拆 bigram 子词求交；删除遍历词表摘 posting，df=0 回收词条，文档槽位与词条槽位复用以保持内存稳定。
3. **KMP `next/lps` 与 BM 坏字符表、复杂度、为什么还要确认**：`lps[i]` 是最长相等前后缀，失配按 `lps[j-1]` 回退、主串不回退故最坏 O(n+m)；BM `bc[c]` 记录字符最右位置，失配右移 `j-bc[c]`，平均次线性；bigram 候选只是"字都出现"的必要条件，`"银杏，杏大，大道"` 会被候选选中但无连续短语，用 KMP 在正文复核计命中并排序，避免拼字误命中。
4. **Top-K 为什么 O(n log k)、只换堆顶为什么对**：容量 k 的最小堆堆顶是保留集最差者，遍历 n 个元素仅在优于堆顶时替换并下沉 O(log k)，空间 O(k)；新增元素后新前 k 只可能来自旧前 k ∪ {新元素}，旧前 k 之外的元素已有至少 k 个更优者，故只需比较新元素与堆顶、无需重算全表。
5. **哈希精确查询 / 不用 SQL LIKE / 分支限界状态数、下界与 n>8 近似**：日记名数量大变化快，哈希均摊 O(1) 且支持重名多值与动态删除，优于扫表；全文检索若用 `LIKE '%kw%'` 每查一次全表、无法按命中排序且违反红线；branch-and-bound 状态 `(mask, cur)` 最多 O(2^n·n)，下界取"当前点与每个未访问点各自最小允许出边之和"，是忽略子回路与入度约束的松弛故必为下界，`cost+lb>=best` 剪枝；n>8 时精确搜索空间增长快（n! 或 2^n n²），按分工交给 C 的最近邻 + 2-opt 近似并用 n≤8 分支限界作近似比基准。
