// 阿三信息（AsanInfo）- 项目信息底座（Win32 + Direct2D 版）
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

// ------------------------------------------------------------------ 产品标识
// 界面/提示里用中文名；exe 名、配置文件名、数据目录、注册表值一律 ASCII，脚本和命令行都省事
constexpr wchar_t kAppName[] = L"阿三信息";
constexpr wchar_t kAppSlug[] = L"AsanInfo";

// ------------------------------------------------------------------ 尺寸（DIP）
constexpr float kCardW      = 540.0f;   // 展开态卡片宽
constexpr float kCardH      = 660.0f;   // 展开态卡片高
constexpr float kMiniW      = 36.0f;    // 折叠态小胶囊宽（只有一个圆点）
constexpr float kMiniH      = 14.0f;
constexpr float kPadExpand  = 26.0f;    // 展开态四周留给阴影
constexpr float kPadMini    = 5.0f;
constexpr float kRadius     = 16.0f;
constexpr float kRadiusMini = 7.0f;     // 折叠态小胶囊圆角（正好是个胶囊）

constexpr float kTitleH     = 38.0f;
constexpr float kSearchPad  = 8.0f;
constexpr float kSearchH    = 30.0f;
constexpr float kSideW      = 134.0f;   // 侧栏默认宽（真实宽度存在 Config.sideW）
constexpr float kStatusH    = 30.0f;

// 拖边改尺寸的上下限（DIP）。卡片宽高和侧栏宽都可以拖，这里夹住别拖没了
constexpr float kCardWMin   = 420.0f;
constexpr float kCardWMax   = 1400.0f;
constexpr float kCardHMin   = 380.0f;
constexpr float kCardHMax   = 1600.0f;
constexpr float kSideWMin   = 96.0f;
constexpr float kContentMinW = 300.0f;  // 正文至少留这么宽，侧栏不能一直撑
constexpr float kGripEdge   = 5.0f;     // 卡片边缘多厚算「可以拖」
constexpr float kGripCorner = 14.0f;    // 角的判定范围（比边优先）
constexpr float kSideGrip   = 4.0f;     // 分隔条两侧各几 DIP 能抓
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
constexpr float kPageBarH   = 26.0f;    // 页签栏高度
constexpr float kPageTabMin = 52.0f;    // 页签最小宽
constexpr float kPageTabMax = 150.0f;   // 页签最大宽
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
    int  x            = INT_MIN;         // 展开态卡片左上角（物理像素）
    int  y            = INT_MIN;
    int  miniX        = INT_MIN;         // 折叠小胶囊的位置，和卡片分开存，互不影响
    int  miniY        = INT_MIN;
    int  shotKey      = 1;               // 1 = 全局 F10 截屏
    int  floatDrift   = 1;               // 1 = 折叠胶囊隔一会儿挪几个像素（防烧屏）
    int  floatFade    = 1;               // 1 = 折叠胶囊闲置后自动淡出
    int  cardW        = (int)kCardW;     // 展开态卡片宽（拖边改）
    int  cardH        = (int)kCardH;
    int  sideW        = (int)kSideW;     // 左栏宽（拖分隔条改）
    std::wstring jzExe;                 // 旧键 JzExe：快捷执行默认模板的来源（机战账号队列.exe）
    std::wstring execCmd;               // 快捷执行的命令模板，含 {account} {password} 占位符
    // 外部工具：都是独立 exe，主程序只负责拉起，不在本进程里加载任何东西
    std::wstring toolsDir;               // 工具目录，默认 <exe 目录>\tools
    std::wstring castExe;                // 阿三投屏（电脑端）的 exe，空则按默认位置找
    std::wstring shellExe;               // asanshell 的 exe，空则按默认位置找
    std::wstring sshHost;                // 默认 SSH 主机（备注里没写 host 时用它）
    std::wstring dataDir;               // 运行期解析出的数据目录，不写进 ini
};

// ------------------------------------------------------------------ 数据
// 一个项目下有多页，每页一份独立文本。v2 的单 text 在加载时升级成名为「默认」的一页。
struct DocPage {
    std::wstring id;
    std::wstring name;
    std::wstring text;
    long long    updatedAt = 0;
};

// 项目快捷方式：点一下就启动。kind 0=程序/文件 1=目录 2=网址
struct Shortcut {
    std::wstring name;
    std::wstring target;
    int          kind = 0;
};

// 账号台账：账号 + 密码 + 备注 + 卖状态（Y/N），卖状态每次变更追加一条历史
struct AccHistEntry {
    long long    t    = 0;          // 变更时间（毫秒）
    bool         to   = false;      // 变更后的卖状态：true=已卖(Y) false=未卖(N)
    std::wstring note;              // 这次变更的说明，可以为空
};

struct Account {
    std::wstring id;
    std::wstring account;
    std::wstring password;
    std::wstring note;
    bool         sell = false;      // 卖状态：true=已卖(Y) false=未卖(N)
    long long    createdAt = 0;     // 建号时间（导出「创建时间」列用）
    long long    updatedAt = 0;
    std::vector<AccHistEntry> hist;
};

struct Project {
    std::wstring id;
    std::wstring name;
    std::vector<DocPage> pages;
    std::vector<Shortcut> shortcuts;
    std::vector<Account> accounts;      // 账号跟着项目走：点哪个项目就看哪个项目的账号
    long long    updatedAt = 0;
};

struct Store {
    int                  version = 3;
    std::wstring         activeId;      // 当前项目
    std::wstring         activePageId;  // 当前页
    std::vector<Project> projects;
    std::vector<Shortcut> common;       // 常用快捷方式库（跨项目共用）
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
    int          viewFrom = 0;      // 上次绘制窗口的起始列
    int          viewTo   = 0;      // 上次绘制窗口的结束列；点击按这一段做命中测试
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
enum FocusKind { kFocusNone = 0, kFocusSearch, kFocusName, kFocusEditor, kFocusPageName,
                 kFocusQuickName, kFocusAccSearch };

// 能拖的地方：四条边、四个角（角的返回值是两条边相或）、侧栏分隔条
enum GrabKind {
    kGrabNone   = 0,
    kGrabLeft   = 1,
    kGrabRight  = 2,
    kGrabTop    = 4,
    kGrabBottom = 8,
    kGrabSide   = 16
};

enum ButtonId {
    kBtnNone = 0,
    kBtnMenu, kBtnCollapse, kBtnExpand,
    kBtnScope, kBtnNewProject,
    kBtnCopyAll, kBtnExportOne, kBtnExportAll,
    kBtnAddPage, kBtnAccTab,
    kBtnCount
};

struct UiState {
    FocusKind focus      = kFocusEditor;
    int       hoverProj  = -1;
    int       hoverGutter = -1;
    int       hoverBtn   = kBtnNone;
    int       hoverPage  = -1;
    int       hoverQuick = -1;         // 悬停的快捷方式芯片序号
    bool      hoverQuickBtn = false;   // 悬停「快捷」按钮
    int       listScroll = 0;

    bool      dragging   = false;
    POINT     dragMouse  = { 0, 0 };
    RECT      dragWin    = { 0, 0, 0, 0 };
    bool      dragMoved  = false;
    bool      miniClick  = false;       // 在小胶囊上按下的，松手时没拖动就算单击展开

    // 拖边改尺寸 / 拖分隔条改左栏宽
    bool      resizing   = false;
    int       grabEdge   = kGrabNone;
    float     grabCardW  = 0.0f;        // 按下时的卡片宽高（DIP），拖动时以它为基准
    float     grabCardH  = 0.0f;
    bool      sideDrag   = false;

    std::wstring toast;
    DWORD        toastUntil = 0;
    std::wstring status;
    DWORD        statusUntil = 0;

    bool      selectByDrag = false;
    bool      needRepaint  = true;
    bool      ctrlDown     = false;     // Ctrl 是否按下（跟消息走，比 GetKeyState 可靠）

    // 滚动条
    bool      hoverScroll  = false;
    bool      scrollDrag   = false;
    float     scrollGrabY  = 0.0f;      // 按下点相对滑块顶边的偏移

    // 页签
    float     pageScroll   = 0.0f;      // 页签栏横向滚动量（DIP）
    bool      pageDrag     = false;     // 正在拖动页签条（暂未做排序，保留给后续）

    // 左栏项目拖动排序
    bool      projDrag      = false;    // 在项目行上按住了，松手前都算候选拖动
    bool      projDragMoved = false;    // 挪过阈值，才算真的在排序
    int       projDragFrom  = -1;       // 被拖的项目下标
    int       projDragTo    = -1;       // 目标缝位（0..项目数），缝位在行与行之间
    float     projDragY0    = 0.0f;     // 按下时的纵坐标（卡片坐标）

    // 防烧屏：胶囊微移 + 闲置淡出
    int       driftDx       = 0;        // 当前微移偏移（物理像素，只影响显示，不写回配置）
    int       driftDy       = 0;
    int       driftStep     = 0;        // 偏移表的游标，轮着用，肉眼几乎是随机
    DWORD     driftNext     = 0;        // 下次微移的时刻
    DWORD     lastAct       = 0;        // 最后一次操作时刻，闲置从这儿算
    int       winAlpha      = 255;      // 整窗 alpha（0..255），闲置时压下去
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
extern SimpleEdit  g_pageEdit;   // 页签名就地编辑
extern SimpleEdit  g_quickEdit;  // 快捷方式名就地编辑
extern int         g_quickEditIdx;  // 正在改名的快捷方式下标，-1 表示没在改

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
long long    NowMs();

// 文件（UTF-8，写盘走 .tmp + 原子替换）
bool      FileExists(const std::wstring& path);
long long FileSizeOf(const std::wstring& path);
bool      FileReadText(const std::wstring& path, std::wstring* out);
bool      FileWriteText(const std::wstring& path, const std::wstring& text, bool bom);
bool      FileAppendText(const std::wstring& path, const std::wstring& text);

// ------------------------------------------------------------------ 数据层（store.cpp）
void         StoreLoad();
void         StoreSaveNow();
void         StoreSaveAsync();       // 120ms 防抖
void         StoreSyncActiveText();  // 编辑器内容写回当前页
void         StoreMarkDirty();       // StoreSyncActiveText + 防抖保存 + 标记历史待写入入
Project*     ActiveProject();
Project*     FindProject(const std::wstring& id);
void         StoreSelect(const std::wstring& id);
void         StoreAddProject();
void         StoreDeleteProject(const std::wstring& id);
void         StoreDuplicateProject(const std::wstring& id);
void         StoreRenameProject(const std::wstring& id, const std::wstring& name);
void         StoreRenameActive(const std::wstring& name);
void         StoreMoveProject(int from, int toGap);   // 把第 from 个项目插到缝位 toGap（0..n）
std::wstring ActiveNameOr(const wchar_t* fallback);

// 页
DocPage*     FindPage(Project* p, const std::wstring& id);
DocPage*     ActivePage();
int          PageIndexOf(const std::wstring& id);
void         StoreSelectPage(const std::wstring& id);
void         StoreAddPage();
void         StoreDeletePage(const std::wstring& id);
void         StoreRenamePage(const std::wstring& id, const std::wstring& name);
void         StoreMovePage(const std::wstring& id, int dir);

// 就地改名（input.cpp）：没按回车就点了别处时，先把名字提交掉
void         CommitNameEdits();

// 数据目录：默认 <exe 目录>\data，可用 datadir.txt 改到任意位置
std::wstring StoreDir();
std::wstring HistoryDir();
std::wstring StorePathOf();
bool         SetStoreDir(const std::wstring& dir, bool moveFiles);
bool         PickStoreDir();                   // 弹文件夹选择框并迁移

std::wstring ProjectToText(const Project& p);
std::wstring AllToText();
std::wstring SafeFileName(const std::wstring& s);
bool         ExportTextDialog(const std::wstring& suggest, const std::wstring& body);

// ------------------------------------------------------------------ 账号（accounts.cpp）
// 数据和界面都跟着项目走：存 projects.json 的 accounts，正文区切到「账号」页签看列表。
void                  AccInit();                 // 启动时把旧的 data\accounts.json 并进当前项目（只做一次）
std::vector<Account>& AccList();                 // 当前项目的账号
Account*              AccAt(int index);
void                  AccAppendHist(Account& a, bool to, const std::wstring& note); // 状态真变了才记

bool                  AccViewOn();               // 正文区是否在「账号」页
void                  AccViewSet(bool on);
void                  AccViewLayout();           // LayoutCompute 之后算矩形
void                  AccViewPaint(ID2D1RenderTarget* rt);
bool                  AccViewClick(float x, float y, bool dbl);
bool                  AccViewRClick(float x, float y);
void                  AccViewMove(float x, float y);
void                  AccViewDrop();             // 松开左键：结束拖动排序
bool                  AccViewWheel(float x, float y, int delta);
bool                  AccViewKey(WPARAM vk, bool ctrl);
void                  AccViewChar(wchar_t ch);
void                  AccViewText(const std::wstring& text);
void                  AccViewRefresh();          // 数据变了：重算列表、重画
void                  AccViewDropDialogs();      // 关掉编辑/改卖/设置执行命令三个弹窗
void                  AccViewOpenExecCmd();     // 直接弹「设置账号执行命令」
int                   AccViewCount();
bool                  AccViewSearchFocus();
std::wstring          AccViewStatusText();       // 状态栏那行
int                   AccSelectedIndex();        // 当前选中的账号下标，-1 表示没选
void                  AccSelfTest();             // 逻辑自检（不碰真实数据），报告写 data\acc-selftest.txt

// ------------------------------------------------------------------ 外部工具（tools.cpp）
// 阿三投屏（电脑端）和 asanshell 都是独立 exe：主程序只 CreateProcess 拉起，
// 自己一个字节都不加载，所以常驻内存不受影响。
enum ToolKind { kToolCast = 0, kToolShell = 1 };

std::wstring ToolDir();                          // 工具根目录（ini 可改，默认 <exe>\tools）
bool         ToolExe(ToolKind kind, std::wstring* out);   // 找不到返回 false
void         ToolRunCast();                      // 拉起电脑端投屏
void         ToolRunShell();                     // 拉起 asanshell，带上当前选中账号
void         ToolRunShellFor(int accIndex);      // 带上指定账号（-1 = 不带）
void         ToolOpenDir();                      // 资源管理器打开工具目录
void         ToolPinToProject();                 // 把两个工具写成本项目的快捷方式
void         ToolHint();                         // 工具缺失时给一句人话

// ------------------------------------------------------------------ 手机同步（sync.cpp）
// PC 起一个只在局域网里开的 HTTP 服务，手机扫二维码拿到地址和一次性配对码。
// 数据不整包覆盖：先比对成一条条，用户在手机上勾选哪些合并、冲突怎么处理。
#define WM_ASANINFO_SYNC_APPLIED (WM_APP + 30)

void           SyncOpenWindow();                 // 起服务 + 开二维码窗
void           SyncStop();                       // 停服务（关窗时自动调）
void           SyncOnUiReload();                 // 同步写盘后由界面线程重新加载
const wchar_t* SyncStatusLine();

// 二维码编码（qr.cpp）：只做 Byte 模式 + 纠错 L + 版本 1~6（<=134 字节）
bool QrBuild(const char* text, std::vector<uint8_t>* modules, int* size);

// ------------------------------------------------------------------ 修改历史（history.cpp）
struct HistEntry {
    long long    t = 0;            // 记录时间（毫秒）
    std::wstring text;
};
void         HistoryInit();                       // 建 history 目录
void         HistoryTouch();                      // 内容变了，等下一个整分钟记一条
void         HistoryTick();                       // 定时器里调：到点才真正落盘
void         HistoryFlush();                      // 退出前把待写的快照落盘
void         HistoryLoad(const std::wstring& projectId, const std::wstring& pageId,
                         std::vector<HistEntry>* out);
void         HistoryCapture(bool force);          // 立即记一条（force 忽略分钟节流）
void         HistoryShowForActive();              // 打开历史窗口
void         HistoryClearForActive();
long long    HistoryBytesTotal();
void         HistoryWindowClose();
bool         g_histWndAlive();
void         HistoryRefresh();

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

// 剪贴板：单行输入框（搜索框、改名框）也要能复制粘贴，所以单独抽出来
bool         ClipGetText(std::wstring* out);                  // 读 Unicode 文本，没有就返回 false
void         ClipPutText(const std::wstring& text);           // 写 Unicode 文本
std::wstring ClipFlattenText(const std::wstring& text);        // 多行压成一行（换行/制表符变空格）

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
    D2D1_RECT_F pageBar{}, btnAddPage{};
    float pageScrollMax = 0.0f;            // 页签超出可视宽度时能滚多远
    std::vector<D2D1_RECT_F> pageTabs;     // 页签矩形（卡片坐标）
    std::vector<std::wstring> pageLabels;  // 页签上显示的名字（可被省略号截断）
    std::vector<std::wstring> pageIds;     // 与 pageTabs 一一对应的页 id
    D2D1_RECT_F btnQuick{};                // 页签栏右端「快捷」按钮
    std::vector<D2D1_RECT_F> quickChips;   // 快捷方式芯片（从右往左排，卡片坐标）
    std::vector<int> quickIdx;             // 与 quickChips 对应的 shortcuts 下标
    D2D1_RECT_F editor{}, gutter{}, textArea{};
    D2D1_RECT_F scrollTrack{};          // 滚动条槽（卡片坐标）
    // 账号页（正文区切换成账号列表时用）
    D2D1_RECT_F accTab{};               // 页签栏最左边常驻的「账号」页签
    D2D1_RECT_F accSearchRow{}, accSearch{}, accCount{}, accChkShow{};
    D2D1_RECT_F accList{}, accActions{};
    std::vector<D2D1_RECT_F> accBtns;   // 新增/编辑/改卖/执行/复制/导出/导入
    float accScrollMax = 0.0f;
    D2D1_RECT_F status{}, statusText{}, btnCopyAll{}, btnExportOne{}, btnExportAll{};
    D2D1_RECT_F miniBtn{};              // 折叠态整块胶囊（点它就展开）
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
void  PaintCore(ID2D1RenderTarget* rt);
void  PaintEditor(ID2D1RenderTarget* rt);
void  PaintBackdrop(ID2D1RenderTarget* rt);                            // 阴影 + 卡片底 + 静态分隔线
void  PaintForeground(ID2D1RenderTarget* rt);                          // 文字与所有可变元素
void  PaintScrollbar(ID2D1RenderTarget* rt);
void  PaintTextCacheClear();   // 文本或画刷变了，缓存的行走 TextLayout 必须扔
void  DrawTextBox(ID2D1RenderTarget* rt, const D2D1_RECT_F& box, const std::wstring& text,
                  IDWriteTextFormat* fmt, ID2D1Brush* brush,
                  DWRITE_TEXT_ALIGNMENT align, bool clipToBox);
void  FillRoundRect(ID2D1RenderTarget* rt, const D2D1_RECT_F& r, float radius, ID2D1Brush* brush);
float CharAdvPublic(wchar_t c);
// 输入框（搜索框 / 项目名 / 页签名）按真实排版量列宽：xs[i] 是第 i 列的 x，长度 = 字符数 + 1
std::vector<float> UiMeasure(IDWriteTextFormat* fmt, const std::wstring& text);
void  UiFitWindow(const std::vector<float>& xs, int caret, float availW, int* from, int* to);
void  UiWindow(const std::vector<float>& xs, int caret, float availW, int* ioFrom, int* ioTo);
int   UiCaretFromX(const std::vector<float>& xs, float x, int fromCol);
D2D1_POINT_2F ToCard(float px, float py);

void   LayoutCompute();
void   LAYOUT_ApplyToWindow(bool reposition);
void   LAYOUT_SetCardSize(int cardW, int cardH, int winX, int winY);  // 改窗口大小（左上角给物理像素）
void   LAYOUT_SetSideW(int sideW);                                     // 只改左栏宽，窗口尺寸不变
void   LAYOUT_ApplyDrift();                                            // 只把微移偏移应用到窗口位置，不动配置
void   FloatTick();                                                    // 200ms 一跳：闲置淡出 + 定时微移
void   FloatActivity();                                                // 有人碰窗口就记一下，闲置计时归零
void   FloatResetDrift();                                              // 偏移归零并贴回配置里的坐标
void   Paint();
void   InvalidateAll();
void   RepaintNow();
void   RepaintAsync();   // 合并到队列尾部，连续滚轮只画一帧

// ui.cpp
int    UiProjectRowAt(float x, float y, int* index);
int    UiButtonAt(float x, float y);
int    UiPageTabAt(float x, float y);       // 页签索引，命中「+」返回 -2，都不中 -1
int    UiQuickChipAt(float x, float y, int* outShortcut); // 命中芯片返回芯片序号，命中「快捷」返回 -2，都不中 -1
int    UiGrabZoneAt(float x, float y);      // 可拖边界：GrabKind（卡片的边/角或分隔条）
bool   UiGrabCursor(float x, float y);      // 按当前悬停位置换鼠标形状，换过返回 true
void   UiSetToast(const std::wstring& text);
void   UiSetStatus(const std::wstring& text);
void   UiSearchRun();
void   UiSearchStep(int dir);
void   UiSearchClear();
void   UiGotoMatch(int index);

// main.cpp
void   ShowWindowMenu();
void   ShowQuickMenu();                    // 项目快捷方式菜单（打开 / 添加 / 删除）
void   StartQuickRename(int index);        // 芯片上就地改快捷方式名
void   ShortcutRun(const Shortcut& sc);    // 执行一条快捷方式
void   StoreAddShortcut(const Shortcut& sc);
void   StoreRemoveShortcut(int index);
void   StoreRenameShortcut(int index, const std::wstring& name);

std::vector<Shortcut> ProbeCommonShortcuts();  // 扫描常用的 IDE / 工具目录，生成候选
void   ShowEditorMenu(float x, float y);   // 卡片坐标
void   ShowPageMenu(int tabIndex);
void   ShowProjectMenu(int index);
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

// shot.cpp —— F10 截屏
constexpr UINT kShotHotkeyId = 0x5A10;
void   ShotTake();                        // 抓全屏 → 存 PNG → 进剪贴板 → toast
bool   ShotHotkeyRegister(HWND hwnd);     // 注册全局 F10
void   ShotHotkeyUnregister(HWND hwnd);
bool   ShotHotkeyActive();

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

