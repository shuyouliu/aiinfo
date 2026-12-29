// 阿三投屏 - 二维码编码器（自研，零第三方库）
// 只做 Byte 模式 + 纠错等级 L + 版本 1~6（内容 <= 134 字节），足够放 asancast:// 配对串。
// 参考 ISO/IEC 18004。
#include "common.h"

namespace {

struct QrSpec {
    int version;
    int size;
    int total;      // 总码字数
    int ec;         // 每块纠错码字数
    int g1n;        // 第 1 组块数
    int g1d;        // 第 1 组每块数据码字
    int g2n;
    int g2d;
};

// 纠错等级 L 的各版本参数
const QrSpec kSpecs[] = {
    {1, 21, 26, 7, 1, 19, 0, 0},
    {2, 25, 44, 10, 1, 34, 0, 0},
    {3, 29, 70, 15, 1, 55, 0, 0},
    {4, 33, 100, 20, 1, 80, 0, 0},
    {5, 37, 134, 26, 1, 108, 0, 0},
    {6, 41, 172, 18, 2, 68, 0, 0},
};
constexpr int kSpecCount = (int)(sizeof(kSpecs) / sizeof(kSpecs[0]));

// 校正图形中心坐标（版本 1 没有）
const int kAlign[7][4] = {
    {0, 0, 0, 0},
    {6, 18, 0, 0},
    {6, 22, 0, 0},
    {6, 26, 0, 0},
    {6, 30, 0, 0},
    {6, 34, 0, 0},
};

uint8_t g_exp[512];
uint8_t g_log[256];
bool g_gfReady = false;

void GfInit()
{
    if (g_gfReady) return;
    int x = 1;
    for (int i = 0; i < 255; ++i) {
        g_exp[i] = (uint8_t)x;
        g_log[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x100) x ^= 0x11D;   // 本原多项式 x^8+x^4+x^3+x^2+1
    }
    for (int i = 255; i < 512; ++i) g_exp[i] = g_exp[i - 255];
    g_gfReady = true;
}

inline uint8_t GfMul(uint8_t a, uint8_t b)
{
    if (a == 0 || b == 0) return 0;
    return g_exp[(int)g_log[a] + (int)g_log[b]];
}

// 生成多项式：prod (x - a^i), i=0..ec-1，返回系数（最高次为 1，忽略）
void RsGenerator(int ec, std::vector<uint8_t>* gen)
{
    gen->assign(ec, 0);
    (*gen)[ec - 1] = 1;                 // 常数项初始 1，用倒序存放：gen[0] 是 x^0 系数
    uint8_t root = 1;
    for (int i = 0; i < ec; ++i) {
        // 乘 (x - root)
        for (int j = 0; j < ec; ++j) {
            (*gen)[j] = GfMul((*gen)[j], root);
            if (j + 1 < ec) (*gen)[j] ^= (*gen)[j + 1];
        }
        root = GfMul(root, 2);
    }
}

// 计算一块的纠错码
void RsEncode(const uint8_t* data, int len, int ec, std::vector<uint8_t>* out)
{
    std::vector<uint8_t> gen;
    RsGenerator(ec, &gen);
    std::vector<uint8_t> rem(ec, 0);
    for (int i = 0; i < len; ++i) {
        uint8_t factor = data[i] ^ rem[0];
        for (int j = 0; j < ec - 1; ++j) rem[j] = rem[j + 1];
        rem[ec - 1] = 0;
        if (factor) {
            for (int j = 0; j < ec; ++j) rem[j] ^= GfMul(gen[j], factor);
        }
    }
    out->assign(rem.begin(), rem.end());
}

struct BitBuf {
    std::vector<uint8_t> bits;
    void Put(uint32_t value, int count)
    {
        for (int i = count - 1; i >= 0; --i) bits.push_back((uint8_t)((value >> i) & 1));
    }
};

inline void SetMod(std::vector<uint8_t>* m, int size, int x, int y, uint8_t v)
{
    (*m)[(size_t)y * size + x] = v;
}

// 定位图形（含分隔符）
void DrawFinder(std::vector<uint8_t>* m, std::vector<uint8_t>* fn, int size, int ox, int oy)
{
    for (int y = -1; y <= 7; ++y) {
        for (int x = -1; x <= 7; ++x) {
            int px = ox + x;
            int py = oy + y;
            if (px < 0 || py < 0 || px >= size || py >= size) continue;
            uint8_t v = 0;
            if (x >= 0 && x <= 6 && y >= 0 && y <= 6) {
                bool edge = (x == 0 || x == 6 || y == 0 || y == 6);
                bool core = (x >= 2 && x <= 4 && y >= 2 && y <= 4);
                v = (edge || core) ? 1 : 0;
            }
            SetMod(m, size, px, py, v);
            (*fn)[(size_t)py * size + px] = 1;
        }
    }
}

void DrawAlignment(std::vector<uint8_t>* m, std::vector<uint8_t>* fn, int size, int cx, int cy)
{
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            int px = cx + x;
            int py = cy + y;
            if (px < 0 || py < 0 || px >= size || py >= size) continue;
            int ax = x < 0 ? -x : x;
            int ay = y < 0 ? -y : y;
            bool edge = (ax == 2 || ay == 2);
            bool center = (x == 0 && y == 0);
            uint8_t v = (edge || center) ? 1 : 0;
            SetMod(m, size, px, py, v);
            (*fn)[(size_t)py * size + px] = 1;
        }
    }
}

void DrawFunctionPatterns(const QrSpec& sp, std::vector<uint8_t>* m, std::vector<uint8_t>* fn)
{
    int size = sp.size;
    m->assign((size_t)size * size, 0);
    fn->assign((size_t)size * size, 0);

    // 三个定位图形 + 分隔符
    DrawFinder(m, fn, size, 0, 0);
    DrawFinder(m, fn, size, size - 7, 0);
    DrawFinder(m, fn, size, 0, size - 7);

    // 定时图形
    for (int i = 8; i < size - 8; ++i) {
        uint8_t v = (i % 2 == 0) ? 1 : 0;
        SetMod(m, size, i, 6, v);
        (*fn)[(size_t)6 * size + i] = 1;
        SetMod(m, size, 6, i, v);
        (*fn)[(size_t)i * size + 6] = 1;
    }

    // 校正图形（版本 >= 2）
    if (sp.version >= 2) {
        // 坐标表按版本号索引（0 号位留给版本 1），所以要减一
        const int* a = kAlign[sp.version - 1];
        int n = 0;
        while (n < 4 && a[n] != 0) ++n;
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) {
                // 跳过与三个定位图形重叠的三个角
                if ((i == 0 && j == 0) || (i == 0 && j == n - 1) || (i == n - 1 && j == 0)) continue;
                DrawAlignment(m, fn, size, a[j], a[i]);
            }
        }
    }

    // 固定黑点
    SetMod(m, size, 8, size - 8, 1);
    (*fn)[(size_t)(size - 8) * size + 8] = 1;

    // 预留格式信息区
    for (int i = 0; i < 9; ++i) {
        if (i != 6) {
            (*fn)[(size_t)8 * size + i] = 1;
            (*fn)[(size_t)i * size + 8] = 1;
        }
    }
    (*fn)[(size_t)8 * size + 8] = 1;
    for (int i = 0; i < 8; ++i) {
        (*fn)[(size_t)(size - 1 - i) * size + 8] = 1;
        (*fn)[(size_t)8 * size + (size - 1 - i)] = 1;
    }
}

int FormatBits(int mask)
{
    // 纠错等级 L = 01
    int data = (1 << 3) | mask;         // 5 bit
    int v = data << 10;
    // BCH(15,5)，生成多项式 0x537
    for (int i = 14; i >= 10; --i) {
        if (v & (1 << i)) v ^= 0x537 << (i - 10);
    }
    return ((data << 10) | v) ^ 0x5412;
}

void PlaceFormat(std::vector<uint8_t>* m, int size, int fmt)
{
    for (int i = 0; i < 15; ++i) {
        int bit = (fmt >> i) & 1;
        // 左上角一份
        if (i < 6) SetMod(m, size, 8, i, (uint8_t)bit);
        else if (i == 6) SetMod(m, size, 8, 7, (uint8_t)bit);
        else if (i == 7) SetMod(m, size, 8, 8, (uint8_t)bit);
        else if (i == 8) SetMod(m, size, 7, 8, (uint8_t)bit);
        else SetMod(m, size, 14 - i, 8, (uint8_t)bit);
        // 另一份：前 8 位贴在右下竖排，其余贴在左下横排
        if (i < 8) SetMod(m, size, size - 1 - i, 8, (uint8_t)bit);
        else SetMod(m, size, 8, size - 15 + i, (uint8_t)bit);
    }
}

inline bool MaskBit(int mask, int x, int y)
{
    switch (mask) {
    case 0: return ((x + y) % 2) == 0;
    case 1: return (y % 2) == 0;
    case 2: return (x % 3) == 0;
    case 3: return ((x + y) % 3) == 0;
    case 4: return (((y / 2) + (x / 3)) % 2) == 0;
    case 5: return (((x * y) % 2) + ((x * y) % 3)) == 0;
    case 6: return ((((x * y) % 2) + ((x * y) % 3)) % 2) == 0;
    case 7: return ((((x + y) % 2) + ((x * y) % 3)) % 2) == 0;
    default: return false;
    }
}

int Penalty(const std::vector<uint8_t>& m, int size)
{
    int score = 0;

    // 规则 1：行/列连续同色 >= 5
    for (int y = 0; y < size; ++y) {
        int run = 1;
        for (int x = 1; x < size; ++x) {
            if (m[(size_t)y * size + x] == m[(size_t)y * size + x - 1]) ++run;
            else { if (run >= 5) score += 3 + (run - 5); run = 1; }
        }
        if (run >= 5) score += 3 + (run - 5);
    }
    for (int x = 0; x < size; ++x) {
        int run = 1;
        for (int y = 1; y < size; ++y) {
            if (m[(size_t)y * size + x] == m[(size_t)(y - 1) * size + x]) ++run;
            else { if (run >= 5) score += 3 + (run - 5); run = 1; }
        }
        if (run >= 5) score += 3 + (run - 5);
    }

    // 规则 2：2x2 同色块
    for (int y = 0; y + 1 < size; ++y) {
        for (int x = 0; x + 1 < size; ++x) {
            uint8_t v = m[(size_t)y * size + x];
            if (v == m[(size_t)y * size + x + 1] &&
                v == m[(size_t)(y + 1) * size + x] &&
                v == m[(size_t)(y + 1) * size + x + 1]) {
                score += 3;
            }
        }
    }

    // 规则 3：1011101 前后带 4 个白
    const uint8_t pat1[11] = {1,0,1,1,1,0,1,0,0,0,0};
    const uint8_t pat2[11] = {0,0,0,0,1,0,1,1,1,0,1};
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x + 11 <= size; ++x) {
            bool m1 = true, m2 = true;
            for (int k = 0; k < 11; ++k) {
                uint8_t v = m[(size_t)y * size + x + k];
                if (v != pat1[k]) m1 = false;
                if (v != pat2[k]) m2 = false;
            }
            if (m1) score += 40;
            if (m2) score += 40;
        }
    }
    for (int x = 0; x < size; ++x) {
        for (int y = 0; y + 11 <= size; ++y) {
            bool m1 = true, m2 = true;
            for (int k = 0; k < 11; ++k) {
                uint8_t v = m[(size_t)(y + k) * size + x];
                if (v != pat1[k]) m1 = false;
                if (v != pat2[k]) m2 = false;
            }
            if (m1) score += 40;
            if (m2) score += 40;
        }
    }

    // 规则 4：黑模块比例偏离 50%
    int dark = 0;
    for (size_t i = 0; i < m.size(); ++i) dark += m[i] ? 1 : 0;
    int total = size * size;
    int percent = dark * 100 / total;
    int dev = percent > 50 ? percent - 50 : 50 - percent;
    score += (dev / 5) * 10;

    return score;
}

}  // namespace

bool QrBuild(const char* text, std::vector<uint8_t>* modules, int* sizeOut)
{
    if (!text || !modules || !sizeOut) return false;

    GfInit();

    size_t len = strlen(text);
    // 选定能装下的最小版本（Byte 模式，头部 4+8 位）
    const QrSpec* sp = nullptr;
    for (int i = 0; i < kSpecCount; ++i) {
        int dataCodewords = kSpecs[i].g1n * kSpecs[i].g1d + kSpecs[i].g2n * kSpecs[i].g2d;
        int capacityBits = dataCodewords * 8 - 12;
        if ((int)len * 8 <= capacityBits) { sp = &kSpecs[i]; break; }
    }
    if (!sp) return false;

    int dataCodewords = sp->g1n * sp->g1d + sp->g2n * sp->g2d;
    int blocks = sp->g1n + sp->g2n;

    // 1) 比特流：模式 0100 + 长度(8) + 内容 + 终止符 + 补齐
    BitBuf bb;
    bb.Put(4, 4);
    bb.Put((uint32_t)len, 8);
    for (size_t i = 0; i < len; ++i) bb.Put((uint8_t)text[i], 8);
    int capBits = dataCodewords * 8;
    int term = capBits - (int)bb.bits.size();
    if (term > 4) term = 4;
    for (int i = 0; i < term; ++i) bb.bits.push_back(0);
    while (bb.bits.size() % 8 != 0) bb.bits.push_back(0);

    std::vector<uint8_t> data;
    data.reserve(dataCodewords);
    for (size_t i = 0; i < bb.bits.size(); i += 8) {
        uint8_t b = 0;
        for (int k = 0; k < 8; ++k) b = (uint8_t)((b << 1) | bb.bits[i + k]);
        data.push_back(b);
    }
    uint8_t pad[2] = {0xEC, 0x11};
    int padIdx = 0;
    while ((int)data.size() < dataCodewords) data.push_back(pad[padIdx++ & 1]);

    // 2) 分块、算纠错、交织
    std::vector<std::vector<uint8_t>> dataBlocks;
    std::vector<std::vector<uint8_t>> ecBlocks;
    int offset = 0;
    for (int b = 0; b < blocks; ++b) {
        int n = (b < sp->g1n) ? sp->g1d : sp->g2d;
        std::vector<uint8_t> blk(data.begin() + offset, data.begin() + offset + n);
        offset += n;
        std::vector<uint8_t> ecc;
        RsEncode(blk.data(), n, sp->ec, &ecc);
        dataBlocks.push_back(blk);
        ecBlocks.push_back(ecc);
    }
    std::vector<uint8_t> codewords;
    codewords.reserve(sp->total);
    int maxData = sp->g2n > 0 ? sp->g2d : sp->g1d;
    for (int i = 0; i < maxData; ++i) {
        for (size_t b = 0; b < dataBlocks.size(); ++b) {
            if (i < (int)dataBlocks[b].size()) codewords.push_back(dataBlocks[b][i]);
        }
    }
    for (int i = 0; i < sp->ec; ++i) {
        for (size_t b = 0; b < ecBlocks.size(); ++b) {
            codewords.push_back(ecBlocks[b][i]);
        }
    }
    if ((int)codewords.size() != sp->total) return false;

    // 调试：ASANCAST_QRDUMP=<路径> 时把码字导成十六进制文本
    if (const char* dumpPath = getenv("ASANCAST_QRDUMP")) {
        if (FILE* fp = fopen(dumpPath, "wb")) {
            for (size_t i = 0; i < codewords.size(); ++i) fprintf(fp, "%02X ", codewords[i]);
            fprintf(fp, "\n");
            fclose(fp);
        }
    }

    // 3) 功能图形
    const int size = sp->size;
    std::vector<uint8_t> base;
    std::vector<uint8_t> fn;
    DrawFunctionPatterns(*sp, &base, &fn);

    // 4) 数据按之字形填进去（此处不落盘，先记位置顺序）
    std::vector<int> order;
    order.reserve((size_t)size * size);
    int colPair = size - 1;
    bool upward = true;
    while (colPair > 0) {
        if (colPair == 6) colPair = 5;   // 跳过定时图形那一列
        for (int k = 0; k < size; ++k) {
            int y = upward ? (size - 1 - k) : k;
            for (int c = 0; c < 2; ++c) {
                int x = colPair - c;
                if (x < 0) continue;
                if (!fn[(size_t)y * size + x]) order.push_back(y * size + x);
            }
        }
        colPair -= 2;
        upward = !upward;
    }

    // 5) 逐个掩码试一遍，取罚分最低的
    //    调试用：环境变量 ASANCAST_QRMASK=0..7 可强制指定掩码，便于和参考实现逐模块对齐
    int forceMask = -1;
    {
        const char* env = getenv("ASANCAST_QRMASK");
        if (env && env[0] >= '0' && env[0] <= '7' && env[1] == 0) forceMask = env[0] - '0';
    }

    int bestMask = -1;
    int bestScore = 0x7FFFFFFF;
    std::vector<uint8_t> best;
    for (int mask = 0; mask < 8; ++mask) {
        if (forceMask >= 0 && mask != forceMask) continue;
        std::vector<uint8_t> m = base;
        size_t bitIdx = 0;
        for (size_t i = 0; i < order.size(); ++i) {
            int pos = order[i];
            int y = pos / size;
            int x = pos % size;
            uint8_t bit = 0;
            if (bitIdx < codewords.size() * 8) {
                bit = (codewords[bitIdx >> 3] >> (7 - (bitIdx & 7))) & 1;
            }
            ++bitIdx;
            if (MaskBit(mask, x, y)) bit ^= 1;
            m[pos] = bit;
        }
        PlaceFormat(&m, size, FormatBits(mask));
        if (const char* p = getenv("ASANCAST_QROPATH")) {
            if (mask == forceMask) {
                if (FILE* fp = fopen(p, "wb")) {
                    for (size_t i = 0; i < order.size(); ++i) {
                        int pos = order[i];
                        fprintf(fp, "%d %d %d\n", (int)i, pos % size, pos / size);
                    }
                    fclose(fp);
                }
            }
        }
        int score = Penalty(m, size);
        if (score < bestScore) {
            bestScore = score;
            bestMask = mask;
            best.swap(m);
        }
    }
    if (bestMask < 0) return false;

    *modules = best;
    *sizeOut = size;
    return true;
}
