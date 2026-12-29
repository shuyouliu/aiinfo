// 阿三投屏 - 图像通路：WIC 解 JPEG / 编码测试帧 / 落盘 BMP
#include "common.h"

namespace {

IWICImagingFactory* g_wic = nullptr;

}  // namespace

bool WicInit()
{
    if (g_wic) return true;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&g_wic)))) {
        g_wic = nullptr;
        return false;
    }
    return true;
}

void WicTerm()
{
    if (g_wic) {
        g_wic->Release();
        g_wic = nullptr;
    }
}

bool DecodeJpeg(const uint8_t* data, size_t len, int* w, int* h, std::vector<uint8_t>* px)
{
    if (!g_wic || !data || len == 0 || !px) return false;

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* conv = nullptr;
    bool ok = false;

    do {
        if (FAILED(g_wic->CreateStream(&stream))) break;
        if (FAILED(stream->InitializeFromMemory((BYTE*)data, (DWORD)len))) break;
        if (FAILED(g_wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &dec))) break;
        if (FAILED(dec->GetFrame(0, &frame))) break;
        if (FAILED(g_wic->CreateFormatConverter(&conv))) break;
        if (FAILED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                    nullptr, 0.0, WICBitmapPaletteTypeCustom))) break;

        UINT ww = 0, hh = 0;
        if (FAILED(conv->GetSize(&ww, &hh))) break;
        if (ww == 0 || hh == 0 || ww > 8192 || hh > 8192) break;

        int stride = (int)ww * 4;
        px->resize((size_t)stride * hh);
        if (FAILED(conv->CopyPixels(nullptr, (UINT)stride, (UINT)px->size(), px->data()))) break;

        *w = (int)ww;
        *h = (int)hh;
        ok = true;
    } while (false);

    if (conv) conv->Release();
    if (frame) frame->Release();
    if (dec) dec->Release();
    if (stream) stream->Release();
    return ok;
}

// 自测用：把一张 BGRA 原图编成 JPEG（走系统 WIC 编码器）
bool EncodeJpeg(const uint8_t* bgra, int w, int h, std::vector<uint8_t>* out)
{
    if (!g_wic || !bgra || w <= 0 || h <= 0 || !out) return false;

    bool ok = false;
    IWICBitmap* bmp = nullptr;
    IStream* mem = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    IPropertyBag2* props = nullptr;

    do {
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &mem))) break;
        if (FAILED(g_wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &enc))) break;
        if (FAILED(enc->Initialize(mem, WICBitmapEncoderNoCache))) break;
        if (FAILED(enc->CreateNewFrame(&frame, &props))) break;
        if (FAILED(frame->Initialize(props))) break;

        {
            WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
            if (FAILED(frame->SetSize((UINT)w, (UINT)h))) break;
            if (FAILED(frame->SetPixelFormat(&fmt))) break;
        }
        if (FAILED(g_wic->CreateBitmapFromMemory((UINT)w, (UINT)h, GUID_WICPixelFormat32bppPBGRA,
                                                 (UINT)w * 4, (UINT)(w * 4 * h), (BYTE*)bgra, &bmp))) break;
        if (FAILED(frame->WriteSource(bmp, nullptr))) break;
        if (FAILED(frame->Commit())) break;
        if (FAILED(enc->Commit())) break;

        {
            STATSTG st;
            memset(&st, 0, sizeof(st));
            if (FAILED(mem->Stat(&st, STATFLAG_NONAME))) break;
            LARGE_INTEGER zero;
            zero.QuadPart = 0;
            if (FAILED(mem->Seek(zero, STREAM_SEEK_SET, nullptr))) break;

            out->resize((size_t)st.cbSize.QuadPart);
            if (out->empty()) break;
            ULONG read = 0;
            if (FAILED(mem->Read(out->data(), (ULONG)out->size(), &read))) break;
            out->resize(read);
            ok = read > 0;
        }
    } while (false);

    if (props) props->Release();
    if (frame) frame->Release();
    if (enc) enc->Release();
    if (mem) mem->Release();
    if (bmp) bmp->Release();
    return ok;
}

bool SaveBmp32(const wchar_t* path, const uint8_t* bgra, int w, int h, int stride)
{
    if (!path || !bgra || w <= 0 || h <= 0) return false;

    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;

    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    memset(&fh, 0, sizeof(fh));
    memset(&ih, 0, sizeof(ih));

    DWORD imageSize = (DWORD)w * 4 * (DWORD)h;

    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize = fh.bfOffBits + imageSize;

    ih.biSize = sizeof(ih);
    ih.biWidth = w;
    ih.biHeight = -h;          // 自顶向下，跟 WIC 输出一致
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    ih.biCompression = BI_RGB;
    ih.biSizeImage = imageSize;

    DWORD written = 0;
    bool ok = WriteFile(f, &fh, sizeof(fh), &written, nullptr) &&
              WriteFile(f, &ih, sizeof(ih), &written, nullptr) &&
              WriteFile(f, bgra, imageSize, &written, nullptr);
    CloseHandle(f);
    (void)stride;
    return ok;
}
