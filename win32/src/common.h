// FloatClock - 项目信息底座（Win32 + Direct2D 版）
// 共享声明：尺寸常量、数据结构、全局状态、跨文件函数
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <string>
#include <vector>
#include <cstdint>

// ------------------------------------------------------------------ 尺寸（DIP）
constexpr float kCardW      = 540.0f;   // 展开态卡片宽
constexpr float kCardH      = 660.0f;   // 展开态卡片高
constexpr float kMiniW      = 300.0f;   // 折叠态卡片宽
constexpr float kMiniH      = 60.0f;
constexpr float kPadExpand  = 26.0f;    // 展开态四周留给阴影
constexpr float kPadMini    = 8.0f;
constexpr float kRadius     = 16.0f;
constexpr float kRadiusMini = 14.0f;

constexpr float kTitleH     = 38.0f;
constexpr float kSearchPad  = 8.0f;
constexpr float kSearchH    = 30.0f;
constexpr float kSideW      = 134.0f;
constexpr float kStatusH    = 30.0f;
constexpr float kRowH       = 28.0f;
constexpr float kHeadH      = 24.0f;
constexpr float kListHeadH  = 22.0f;
constexpr float kGutterW    = 26.0f;
constexpr float kEditorPadL = 4.0f;
constexpr float kEditorPadR = 10.0f;
constexpr float kEditorPadT = 6.0f;
constexpr float kScrollW    = 6.0f;     // 滚动条槽宽
constexpr float kScrollGap  = 3.0f;     // 滚动条与文字区的间距
constexpr float kScrollMinH = 24.0f;    // 滑块最小高度
constexpr float kScrollWide = 10.0f;    // 悬停/拖动时滑块加宽的宽度
constexpr float kFontSize   = 12.0f;
constexpr float kLineH      = 19.5f;    // 12px * 1.62
constexpr float kGutterSize = 10.0f;

// ------------------------------------------------------------------ 配色
inline D2D1_COLOR_F Rgba(int r, int g, int b, float a = 1.0f)
{
    return D2D1::ColorF(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

D2D1_COLOR_F ColBg();
D2D1_COLOR_F ColFg();
D2D1_COLOR_F ColFgDim();
D2D1_COLOR_F ColFgFaint();
D2D1_COLOR_F ColLine();
D2D1_COLOR_F ColHover();
D2D1_COLOR_F ColActive();
D2D1_COLOR_F ColAccent();
D2D1_COLOR_F ColField();
D2D1_COLOR_F ColArc(int kind);          // 1 链接 2 参数 3 路径 4 账号

// ------------------------------------------------------------------ 配置
struct Config {
    bool topMost      = true;
    bool clickThrough = false;
    bool collapsed    = false;
    int  theme        = 0;              // 0 深色 1 浅色
    int  opacity      = 92;             // 20..100
    int  autoStart    = 0;
    int  x            = INT_MIN;
    int  y            = INT_MIN;
};

// ------------------------------------------------------------------ 数据
struct Project {
    std::wstring id;
    std::wstring name;
    std::wstring text;
    long long    updatedAt = 0;
};

struct Store {
    int                  version = 2;
    std::wstring         activeId;
    std::vector<Project> projects;
};

// ------------------------------------------------------------------ 编辑区
enum ArcKind { kArcLink = 1, kArcParam = 2, kArcPath = 3, kArcAcct = 4 };

// 名字不能叫 Arc：wingdi.h 里有同名的 GDI 函数 Arc()，会撞车
struct Token {
    int from = 0;
    int to   = 0;
    int kind = 0;
};

struct VLine {
    int line  = 0;    // 逻辑行号
    int start = 0;    // 该视觉行起始列（相对逻辑行）
    int end   = 0;    // 结束列（不含）
};

struct UndoSnap {
    std::vector<std::wstring> lines;
    size_t anchor = 0;
    size_t caret  = 0;
};

struct TextDoc {
    std::vector<std::wstring> lines{ 1, L"" };
    std::vector<int>          starts{ 0, 0 };      // 每行起始偏移 + 末尾哨兵
    size_t                    anchor = 0;
    size_t                    caret  = 0;

    int                        scrollY   = 0;      // DIP
    std::vector<VLine>         vlines;
    std::vector<float>         vtop;               // 每条视觉行的顶边 DIP
    std::vector<int>           vFirst;             // 每个逻辑行在 vlines 里的首索引
    float                      contentH  = 0.0f;
    float                      layoutW   = -1.0f;  // 折行宽度快照
    int                        totalLines = 1;

    std::vector<UndoSnap>      undo;
    std::vector<UndoSnap>      redo;
    std::wstring               composing;          // IME 组合串
};

// ------------------------------------------------------------------ 输入框（搜索框 / 项目名）
struct SimpleEdit {
    std::wstring text;
    int          caret = 0;
    bool         active = false;
};

// ------------------------------------------------------------------ 搜索
struct SearchState {
    SimpleEdit                      edit;
    bool                            scopeAll = false;
    std::vector<std::pair<size_t, size_t>> matches;
    int                             index = -1;
    std::wstring                    query;         // 上一次真正执行查找的词
};

// ------------------------------------------------------------------ 界面状态
enum FocusKind { kFocusNone = 0, kFocusSearch, kFocusName, kFocusEditor };

enum ButtonId {
    kBtnNone = 0,
    kBtnMenu, kBtnCollapse, kBtnExpand,
    kBtnScope, kBtnNewProject,
    kBtnCopyAll, kBtnExportOne, kBtnExportAll,
    kBtnCount
};

struct UiState {
    FocusKind focus      = kFocusEditor;
    int       hoverProj  = -1;
    int       hoverGutter = -1;
    int       hoverBtn   = kBtnNone;
    int       listScroll = 0;

    bool      dragging   = false;
    POINT     dragMouse  = { 0, 0 };
    RECT      dragWin    = { 0, 0, 0, 0 };
    bool      dragMoved  = false;

    std::wstring toast;
    DWORD        toastUntil = 0;
    std::wstring status;
    DWORD        statusUntil = 0;

    bool      selectByDrag = false;
    bool      needRepaint  = true;

    // 滚动条
    bool      hoverScroll  = false;
    bool      scrollDrag   = false;
    float     scrollGrabY  = 0.0f;      // 按下点相对滑块顶边的偏移
};

// ------------------------------------------------------------------ 全局
extern HINSTANCE g_hInst;
extern HWND      g_hwnd;
extern int       g_dpi;
extern float     g_s;

extern Config    g_cfg;
extern Store     g_store;
extern TextDoc   g_doc;
extern SearchState g_search;
extern UiState   g_ui;
extern SimpleEdit  g_nameEdit;

extern ID2D1Factory*        g_d2d;
extern IDWriteFactory*      g_dw;
extern ID2D1DCRenderTarget* g_rt;

extern wchar_t   g_ini[MAX_PATH];
extern UINT      g_taskbarCreated;

// ------------------------------------------------------------------ 极小 JSON（json.cpp）
struct JsonValue {
    enum Type { Null, Bool, Num, Str, Arr, Obj };
    Type          type = Null;
    bool          b    = false;
    double        num  = 0;
    std::wstring  str;
    std::vector<JsonValue> arr;
    std::vector<std::pair<std::wstring, JsonValue>> obj;

    const JsonValue* Get(const wchar_t* key) const;
    const JsonValue* At(size_t index) const;
    size_t           Size() const;
};

bool         JsonParse(const std::wstring& text, JsonValue* out);
std::wstring JsonEscape(const std::wstring& s);

// ------------------------------------------------------------------ 工具
std::wstring Utf8ToWide(const std::string& s);
std::string  WideToUtf8(const std::wstring& s);
std::wstring TrimStr(const std::wstring& s);
std::wstring FormatInt(long long v);
void         GetStamp(wchar_t* buf, int cch);      // 2026-12-08 14:30
int          LineCountOf(const std::wstring& text); // 非空行数

// ------------------------------------------------------------------ 数据层（store.cpp）
void         StoreLoad();
void         StoreSaveNow();
void         StoreSaveAsync();
Project*     ActiveProject();
Project*     FindProject(const std::wstring& id);
void         StoreSelect(const std::wstring& id);
void         StoreAddProject();
void         StoreDeleteProject(const std::wstring& id);
void         StoreRenameActive(const std::wstring& name);
std::wstring ActiveNameOr(const wchar_t* fallback);
std::wstring ProjectToText(const Project& p);
std::wstring AllToText();
std::wstring SafeFileName(const std::wstring& s);
bool         ExportTextDialog(const std::wstring& suggest, const std::wstring& body);

// ------------------------------------------------------------------ 编辑区（text.cpp）
std::wstring DocGetText();
void         DocSetText(const std::wstring& text, bool keepCaret = false);
void         DocRebuildStarts();
void         DocEnsureLayout(float width);

void         DocCaretLineCol(int* line, int* col);
size_t       DocOffsetOf(int line, int col);
void         DocSetCaret(size_t pos, bool extend);
bool         DocHasSelection();
void         DocSelRange(size_t* from, size_t* to);
std::wstring DocSelectedText();

void         DocInsert(const std::wstring& text);
void         DocInsertChar(wchar_t ch);
void         DocBackspace();
void         DocDeleteForward();
void         DocCopy();
void         DocCut();
void         DocPaste();
void         DocUndo();
void         DocRedo();
void         DocSelectAll();
void         DocSelectLine(int line);
void         DocSelectParagraph(int line);

void         DocMoveCaret(int dir, bool extend, bool byWord);   // dir: -1 左/上 +1 右/下
void         DocMoveLine(int delta, bool extend);
void         DocHomeEnd(bool end, bool extend);
bool         DocScrollBy(int delta);
void         DocEnsureCaretVisible();
bool         DocScrollTo(int y);
void         DocScrollToRatio(float ratio);
bool         DocScrollBarRects(D2D1_RECT_F* track, D2D1_RECT_F* thumb);  // 不可滚动时返回 false

int          DocVLineAtY(float y, bool* inText);
size_t       DocPosAtPoint(float x, float y, int* outLine);
D2D1_POINT_2F DocCaretPoint();
void         DocGutterLineAt(float y, int* line);               // 行号槽命中

void         DocTokens(int lineIndex, std::vector<Token>& out);
void         DocWordAt(size_t pos, size_t* from, size_t* to);   // 双击选整对
int          DocParagraphRange(int line, int* first, int* last);

// 字体度量（text.cpp 内基于 DirectWrite 初始化一次）
struct Metrics {
    float ascii  = 7.2f;
    float cjk    = 14.4f;
    float ascent = 4.0f;
};
extern Metrics g_metrics;
void         MetricsInit();

// ------------------------------------------------------------------ 布局 / 绘制 / 交互（paint.cpp, ui.cpp）
struct Layout {
    bool  mini = false;
    float pad = kPadExpand;
    float cardW = kCardW, cardH = kCardH;
    float winW = 0, winH = 0;           // 物理像素

    D2D1_RECT_F card{};
    D2D1_RECT_F title{};
    D2D1_RECT_F btnMenu{}, btnCollapse{};
    D2D1_RECT_F search{}, searchIcon{}, searchInput{}, searchCount{}, btnScope{};
    D2D1_RECT_F sidebar{}, sidebarHead{}, btnNew{};
    D2D1_RECT_F list{};
    D2D1_RECT_F contentHead{}, nameBox{}, lineCount{};
    D2D1_RECT_F editor{}, gutter{}, textArea{};
    D2D1_RECT_F scrollTrack{};          // 滚动条槽（卡片坐标）
    D2D1_RECT_F status{}, statusText{}, btnCopyAll{}, btnExportOne{}, btnExportAll{};
    D2D1_RECT_F miniDot{}, miniName{}, miniCount{}, miniTime{}, miniBtn{};
};

extern Layout g_lay;

// 画刷与字体（每帧创建画刷，字体只在 DPI 变化时重建）
struct Brushes {
    ID2D1SolidColorBrush* fg      = nullptr;
    ID2D1SolidColorBrush* dim     = nullptr;
    ID2D1SolidColorBrush* faint   = nullptr;
    ID2D1SolidColorBrush* line    = nullptr;
    ID2D1SolidColorBrush* hover   = nullptr;
    ID2D1SolidColorBrush* active  = nullptr;
    ID2D1SolidColorBrush* accent  = nullptr;
    ID2D1SolidColorBrush* field   = nullptr;
    ID2D1SolidColorBrush* bg      = nullptr;
    ID2D1SolidColorBrush* shadow  = nullptr;
    ID2D1SolidColorBrush* selBg   = nullptr;
    ID2D1SolidColorBrush* hitBg   = nullptr;
    ID2D1SolidColorBrush* hitCur  = nullptr;
    ID2D1SolidColorBrush* caret   = nullptr;
    ID2D1SolidColorBrush* toast   = nullptr;
    ID2D1SolidColorBrush* toastTx = nullptr;
    ID2D1SolidColorBrush* arc[5]  = { nullptr, nullptr, nullptr, nullptr, nullptr };
};

struct FmtSet {
    IDWriteTextFormat* brand = nullptr;
    IDWriteTextFormat* ui10  = nullptr;
    IDWriteTextFormat* ui12  = nullptr;
    IDWriteTextFormat* ui12b = nullptr;
    IDWriteTextFormat* ui13b = nullptr;
    IDWriteTextFormat* mono12 = nullptr;
    IDWriteTextFormat* mono10 = nullptr;
};

extern Brushes g_br;
extern FmtSet  g_fmt;

void  PaintRebuildFonts();
void  PaintCore(ID2D1RenderTarget* rt, const std::wstring& clock);
void  PaintEditor(ID2D1RenderTarget* rt);
void  PaintBackdrop(ID2D1RenderTarget* rt);                            // 阴影 + 卡片底 + 静态分隔线
void  PaintForeground(ID2D1RenderTarget* rt, const std::wstring& clock); // 文字与所有可变元素
void  PaintScrollbar(ID2D1RenderTarget* rt);
void  PaintTextCacheClear();   // 文本或画刷变了，缓存的行走 TextLayout 必须扔
void  DrawTextBox(ID2D1RenderTarget* rt, const D2D1_RECT_F& box, const std::wstring& text,
                  IDWriteTextFormat* fmt, ID2D1Brush* brush,
                  DWRITE_TEXT_ALIGNMENT align, bool clipToBox);
void  FillRoundRect(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, ID2D1Brush* brush);
float CharAdvPublic(wchar_t c);
D2D1_POINT_2F ToCard(float px, float py);

void   LayoutCompute();
void   LAYOUT_ApplyToWindow(bool reposition);
void   Paint();
void   InvalidateAll();
void   RepaintNow();
void   RepaintAsync();   // 合并到队列尾部，连续滚轮只画一帧

// ui.cpp
int    UiProjectRowAt(float x, float y, int* index);
int    UiButtonAt(float x, float y);
void   UiSetToast(const std::wstring& text);
void   UiSetStatus(const std::wstring& text);
void   UiSearchRun();
void   UiSearchStep(int dir);
void   UiSearchClear();
void   UiGotoMatch(int index);

// main.cpp
void   ShowWindowMenu();
void   ShowEditorMenu(float x, float y);   // 卡片坐标
void   ToggleCollapsed(bool collapsed);
void   SaveConfigNow();
void   LoadConfigNow();
void   StartWindowDrag();
void   ApplyClickThrough();
void   ReleaseDib();
void   AddTrayIcon();
void   RemoveTrayIcon();
void   DoExport(bool all);
int    MatchCountOf(const std::wstring& body, const std::wstring& needle);

// input.cpp
void    UpdateImeWindow();
void    OnMouseMove(WPARAM wParam, LPARAM lParam);
void    OnLButtonDown(WPARAM wParam, LPARAM lParam);
void    OnLButtonUp(WPARAM wParam, LPARAM lParam);
void    OnLButtonDblClk(WPARAM wParam, LPARAM lParam);
void    OnRButtonUp(WPARAM wParam, LPARAM lParam);
void    OnMouseWheel(WPARAM wParam, LPARAM lParam);
LRESULT OnKeyDown(WPARAM wParam, LPARAM lParam);
void    OnChar(WPARAM wParam);
void    OnImeStartComposition();
void    OnImeComposition(LPARAM lParam);
void    OnImeEndComposition();

