// 阿三投屏 - 声音通路：winmm waveOut 播放 16bit 小端 PCM
// 环形缓冲 + 若干个定长缓冲轮转，欠载时补静音，积压超阈值丢旧数据，保证声画同步不越拖越远。
#include "common.h"

namespace {

constexpr int kBufCount = 4;
constexpr int kBufBytes = 2048;          // 44100*2ch*2B 下约 11.6ms 一块
constexpr size_t kRingBytes = 24576;     // 约 139ms 的余量，再多久丢老的

struct Slot {
    WAVEHDR hdr;
    uint8_t data[kBufBytes];
};

HWAVEOUT g_wo = nullptr;
Slot g_slots[kBufCount];
CRITICAL_SECTION g_cs;
bool g_csReady = false;
int g_rate = 0;
int g_ch = 0;
bool g_started = false;

std::vector<uint8_t> g_ring;
size_t g_head = 0;      // 读位置
size_t g_count = 0;     // 已存字节

void RingClear()
{
    g_head = 0;
    g_count = 0;
}

// 从环形缓冲取 n 字节，不够的部分补静音
void RingTake(uint8_t* dst, int n)
{
    int got = 0;
    if (g_count > 0) {
        size_t take = (size_t)n < g_count ? (size_t)n : g_count;
        for (size_t i = 0; i < take; ++i) {
            dst[i] = g_ring[(g_head + i) % kRingBytes];
        }
        g_head = (g_head + take) % kRingBytes;
        g_count -= take;
        got = (int)take;
    }
    if (got < n) memset(dst + got, 0, (size_t)(n - got));
}

void FillAndQueue(Slot* s)
{
    EnterCriticalSection(&g_cs);
    RingTake(s->data, kBufBytes);
    LeaveCriticalSection(&g_cs);

    s->hdr.dwBufferLength = kBufBytes;
    s->hdr.dwFlags &= ~WHDR_DONE;
    waveOutWrite(g_wo, &s->hdr, sizeof(WAVEHDR));
}

void CALLBACK WaveProc(HWAVEOUT, UINT msg, DWORD_PTR, DWORD_PTR param1, DWORD_PTR)
{
    if (msg != WOM_DONE) return;
    WAVEHDR* hdr = (WAVEHDR*)param1;
    if (!hdr || !g_started) return;
    for (int i = 0; i < kBufCount; ++i) {
        if (&g_slots[i].hdr == hdr) {
            FillAndQueue(&g_slots[i]);
            break;
        }
    }
}

}  // namespace

bool AudioStart(int rate, int channels)
{
    if (g_started) {
        if (rate == g_rate && channels == g_ch) return true;
        AudioStop();
    }
    if (rate <= 0 || channels <= 0) return false;

    if (!g_csReady) {
        InitializeCriticalSection(&g_cs);
        g_csReady = true;
    }

    g_rate = rate;
    g_ch = channels;
    g_ring.assign(kRingBytes, 0);
    RingClear();

    WAVEFORMATEX fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = (WORD)channels;
    fmt.nSamplesPerSec = (DWORD)rate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = (WORD)(channels * 2);
    fmt.nAvgBytesPerSec = (DWORD)(rate * channels * 2);
    fmt.cbSize = 0;

    if (waveOutOpen(&g_wo, WAVE_MAPPER, &fmt, (DWORD_PTR)WaveProc, 0, CALLBACK_FUNCTION) != MMSYSERR_NOERROR) {
        g_wo = nullptr;
        return false;
    }

    g_started = true;
    for (int i = 0; i < kBufCount; ++i) {
        memset(&g_slots[i].hdr, 0, sizeof(WAVEHDR));
        g_slots[i].hdr.lpData = (LPSTR)g_slots[i].data;
        g_slots[i].hdr.dwBufferLength = kBufBytes;
        waveOutPrepareHeader(g_wo, &g_slots[i].hdr, sizeof(WAVEHDR));
    }
    // 先排两块，约 23ms 延迟，后面 WOM_DONE 续上
    for (int i = 0; i < 2; ++i) FillAndQueue(&g_slots[i]);
    return true;
}

void AudioStop()
{
    if (!g_started) return;
    g_started = false;

    waveOutReset(g_wo);
    for (int i = 0; i < kBufCount; ++i) {
        waveOutUnprepareHeader(g_wo, &g_slots[i].hdr, sizeof(WAVEHDR));
    }
    waveOutClose(g_wo);
    g_wo = nullptr;
}

void AudioPush(const uint8_t* pcm, int len)
{
    if (!g_started || !pcm || len <= 0) return;
    if ((size_t)len > kRingBytes) {
        pcm += (len - (int)kRingBytes);
        len = (int)kRingBytes;
    }

    EnterCriticalSection(&g_cs);
    // 积压太多就丢掉最老的，避免越播越延迟
    if (g_count + (size_t)len > kRingBytes) {
        size_t drop = g_count + (size_t)len - kRingBytes;
        g_head = (g_head + drop) % kRingBytes;
        g_count -= drop;
    }
    size_t tail = (g_head + g_count) % kRingBytes;
    for (int i = 0; i < len; ++i) {
        g_ring[tail] = pcm[i];
        tail = (tail + 1) % kRingBytes;
    }
    g_count += (size_t)len;
    LeaveCriticalSection(&g_cs);
}

void AudioReset()
{
    if (!g_started) return;
    EnterCriticalSection(&g_cs);
    RingClear();
    LeaveCriticalSection(&g_cs);
}
