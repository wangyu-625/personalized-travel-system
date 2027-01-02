/* Huffman 无损压缩（C 本人手写）。
 * 输出格式：in_len(8B 小端) + 频次表(256 项 × 4B 小端) + 位流 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "compress.h"

#define HUFF_LEN_BYTES   8
#define HUFF_FREQ_SIZE   4                      /* 频次每项 4 字节 */
#define HUFF_HEADER_SIZE (HUFF_LEN_BYTES + 256 * HUFF_FREQ_SIZE)

typedef struct HuffNode {
    unsigned char data;
    uint64_t frep;
    struct HuffNode* left;
    struct HuffNode* right;
} HuffNode;

typedef struct {
    int size;
    int capacity;
    HuffNode** arry;
} Minheap;

/* 编码表：以字节值为下标，code 低位对齐，len==0 表示该字节未出现 */
typedef struct {
    uint64_t code;
    int len;
} HuffCode;

HuffNode* CreatHuff(unsigned char data, uint64_t frep) {
    HuffNode* node = (HuffNode*)malloc(sizeof(HuffNode));
    if (node == NULL) {
        return NULL;
    }
    node->data = data;
    node->frep = frep;
    node->left = NULL;
    node->right = NULL;
    return node;
}

static void put_u64le(unsigned char *p, uint64_t v) {
    size_t i;
    for (i = 0; i < 8; i++) {
        p[i] = (unsigned char)((v >> (8 * i)) & 0xFFu);
    }
}

static void put_u32le(unsigned char *p, uint32_t v) {
    size_t i;
    for (i = 0; i < 4; i++) {
        p[i] = (unsigned char)((v >> (8 * i)) & 0xFFu);
    }
}

static uint64_t get_u64le(const unsigned char *p) {
    uint64_t v = 0;
    size_t i;
    for (i = 0; i < 8; i++) {
        v |= ((uint64_t)p[i]) << (8 * i);
    }
    return v;
}

static uint32_t get_u32le(const unsigned char *p) {
    uint32_t v = 0;
    size_t i;
    for (i = 0; i < 4; i++) {
        v |= ((uint32_t)p[i]) << (8 * i);
    }
    return v;
}

void headpify(Minheap* heap,int idx) {
    int smallest = idx;
    int l = idx * 2 + 1;
    int r = idx * 2 + 2;
    if (l < heap->size && heap->arry[l]->frep < heap->arry[smallest]->frep) {
        smallest = l;
    }
    if (r < heap->size && heap->arry[r]->frep < heap->arry[smallest]->frep) {
        smallest = r;
    }
    if (smallest != idx) {
        HuffNode* temp = heap->arry[smallest];
        heap->arry[smallest] = heap->arry[idx];
        heap->arry[idx] = temp;
        headpify(heap,smallest);
    }
}

HuffNode* extractMin(Minheap* heap) {
    HuffNode* min = heap->arry[0];
    heap->arry[0] = heap->arry[heap->size - 1];
    heap->size--;
    headpify(heap,0);
    return min;
}

void insertMinHeap(Minheap* heap,HuffNode* huffnode) {
    heap->size++;
    int i = heap->size - 1;
    while (i > 0 && heap->arry[(i - 1) / 2]->frep > huffnode->frep) {
        heap->arry[i] = heap->arry[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    heap->arry[i] = huffnode;
}

Minheap* creatMinHeap(int capacity) {
    Minheap* heap = (Minheap*)malloc(sizeof(Minheap));
    if (heap == NULL) {
        return NULL;
    }
    heap->size = 0;
    heap->capacity = capacity;
    heap->arry = (HuffNode**)malloc(sizeof(HuffNode*) * (size_t)capacity);
    if (heap->arry == NULL) {
        free(heap);
        return NULL;
    }
    return heap;
}

void buildMinHeap(Minheap* heap) {
    int n = heap->size;
    int i;
    for (i = (n - 1) / 2;i >= 0 ;i--) {
        headpify(heap,i);
    }
}

HuffNode* buildHuffmanTree(const uint64_t frep[256]) {
    HuffNode *left, *top, *right;
    Minheap* heap = creatMinHeap(256);
    size_t i;
    if (heap == NULL) {
        return NULL;
    }
    for (i = 0; i < 256; i++) {
        if (frep[i] == 0) continue;
        heap->arry[heap->size] = CreatHuff((unsigned char)i, frep[i]);
        if (heap->arry[heap->size] == NULL) {
            free(heap->arry);
            free(heap);
            return NULL;
        }
        heap->size++;
    }
    if (heap->size == 0) {
        free(heap->arry);
        free(heap);
        return NULL;
    }
    buildMinHeap(heap);
    while (heap->size > 1) {
        left = extractMin(heap);
        right = extractMin(heap);
        top = CreatHuff(0,left->frep+right->frep);
        if (top == NULL) {
            free(heap->arry);
            free(heap);
            return NULL;
        }
        top->left = left;
        top->right = right;
        insertMinHeap(heap,top);
    }
    top = extractMin(heap);
    free(heap->arry);
    free(heap);
    return top;
}

/* DFS 累积码值：向左 <<1，向右 <<1|1，深度即码长；到叶子写入表。
 * 码长上界受总字节数限制（斐波那契频率为最坏情况），uint64_t 足够。
 * 退化情形：输入只有一种符号时树退化为单节点，深度为 0 无法区分，
 * 此时强制给 1 位码（decode 侧已按单符号快速路径处理）。 */
static void buildCodeTable(HuffNode* root, HuffCode table[256],
                            uint64_t code, int depth)
{
    if (root == NULL) return;
    if (root->left == NULL && root->right == NULL) {
        table[(size_t)root->data].code = code;
        table[(size_t)root->data].len = (depth == 0) ? 1 : depth;
        return;
    }
    buildCodeTable(root->left, table, code << 1, depth + 1);
    buildCodeTable(root->right, table, (code << 1) | 1u, depth + 1);
}

static void freeTree(HuffNode* root) {
    if (root == NULL) {
        return;
    }
    freeTree(root->left);
    freeTree(root->right);
    free(root);
}

int huff_encode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len)
{
    uint64_t frep[256] = {0};
    HuffCode table[256];
    HuffNode* root = NULL;
    unsigned char* buf = NULL;
    size_t total_bits = 0;
    size_t bit_bytes;
    size_t total;
    size_t pos;
    size_t i;
    int ret = -1;
    unsigned char cur = 0;
    int nbits = 0;

    if (out == NULL || out_len == NULL) {
        return -1;
    }
    *out = NULL;
    *out_len = 0;
    if (in == NULL && in_len > 0) {
        return -1;
    }
    for (i = 0; i < in_len; i++) {
        frep[in[i]]++;
    }
    memset(table, 0, sizeof table);

    if (in_len > 0) {
        root = buildHuffmanTree(frep);
        if (root == NULL) {
            return -1;
        }
        buildCodeTable(root, table, 0u, 0);
    }
    for (i = 0; i < 256; i++) {
        size_t clen;
        if (frep[i] == 0) {
            continue;
        }
        clen = (size_t)table[i].len;
        if (clen == 0) {
            freeTree(root);
            return -1;
        }
        if (frep[i] > (uint64_t)((SIZE_MAX - total_bits) / clen)) {
            freeTree(root);
            return -1;
        }
        total_bits += (size_t)frep[i] * clen;
    }
    if (total_bits > SIZE_MAX - 7) {
        freeTree(root);
        return -1;
    }
    bit_bytes = (total_bits + 7) / 8;
    if (bit_bytes > SIZE_MAX - HUFF_HEADER_SIZE) {
        freeTree(root);
        return -1;
    }
    total = HUFF_HEADER_SIZE + bit_bytes;
    buf = (unsigned char*)malloc(total);
    if (buf == NULL) {
        freeTree(root);
        return -1;
    }
    put_u64le(buf, (uint64_t)in_len);
    for (i = 0; i < 256; i++) {
        put_u32le(buf + HUFF_LEN_BYTES + i * HUFF_FREQ_SIZE, (uint32_t)frep[i]);
    }
    pos = HUFF_HEADER_SIZE;
    for (i = 0; i < in_len; i++) {
        uint64_t c = table[in[i]].code;
        int len = table[in[i]].len;
        int k;
        for (k = len - 1; k >= 0; k--) {
            cur = (unsigned char)((cur << 1) | (unsigned char)((c >> k) & 1u));
            nbits++;
            if (nbits == 8) {
                buf[pos++] = cur;
                cur = 0;
                nbits = 0;
            }
        }
    }
    if (nbits > 0) {
        buf[pos++] = (unsigned char)(cur << (8 - nbits));
    }
    *out = buf;
    *out_len = pos;
    freeTree(root);
    ret = 0;
    return ret;
}

int huff_decode(const unsigned char *in, size_t in_len, unsigned char **out, size_t *out_len)
{
    uint64_t freq[256];
    uint64_t original_len;
    uint64_t sum = 0;
    HuffNode* root = NULL;
    unsigned char* buf = NULL;
    size_t n;
    size_t outpos = 0;
    size_t byte_pos;
    int bit_pos = 7;
    HuffNode* node;
    size_t i;

    if (in == NULL || out == NULL || out_len == NULL) {
        return -1;
    }
    *out = NULL;
    *out_len = 0;
    if (in_len < HUFF_HEADER_SIZE) {
        return -1;
    }
    original_len = get_u64le(in);
    for (i = 0; i < 256; i++) {
        uint32_t f = get_u32le(in + HUFF_LEN_BYTES + i * HUFF_FREQ_SIZE);
        if (sum > UINT64_MAX - f) {
            return -1;
        }
        sum += f;
        freq[i] = (uint64_t)f;
    }
    if (sum != original_len) {
        return -1;
    }
    if (original_len > (uint64_t)SIZE_MAX) {
        return -1;
    }
    n = (size_t)original_len;
    if (n == 0) {
        /* 空流：无数据位，无需建树；*out 为 NULL，调用方 free(NULL) 合法 */
        return 0;
    }
    root = buildHuffmanTree(freq);
    if (root == NULL) {
        return -1;
    }
    buf = (unsigned char*)malloc(n);
    if (buf == NULL) {
        freeTree(root);
        return -1;
    }
    if (root->left == NULL && root->right == NULL) {
        memset(buf, (int)root->data, n);
        *out = buf;
        *out_len = n;
        freeTree(root);
        return 0;
    }
    node = root;
    byte_pos = HUFF_HEADER_SIZE;
    while (outpos < n) {
        int bit;
        if (byte_pos >= in_len) {
            free(buf);
            freeTree(root);
            return -1;
        }
        bit = (in[byte_pos] >> bit_pos) & 1;
        bit_pos--;
        if (bit_pos < 0) {
            bit_pos = 7;
            byte_pos++;
        }
        node = bit ? node->right : node->left;
        if (node == NULL) {
            free(buf);
            freeTree(root);
            return -1;
        }
        if (node->left == NULL && node->right == NULL) {
            buf[outpos++] = (unsigned char)node->data;
            node = root;
        }
    }
    *out = buf;
    *out_len = n;
    freeTree(root);
    return 0;
}
