// 阿三信息（AsanInfo）- 极简 JSON 解析（只服务本项目固定的数据文件结构）
// 不引入第三方库：项目文件只有对象/数组/字符串/数字/布尔/null 这几种形态
#include "common.h"
#include <cwchar>
#include <cwctype>

static void SkipWs(const std::wstring& s, size_t& i)
{
    while (i < s.size())
    {
        wchar_t c = s[i];
        if (c == L' ' || c == L'\t' || c == L'\n' || c == L'\r')
        {
            ++i;
            continue;
        }
        break;
    }
}

static int HexVal(wchar_t c)
{
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

static bool ParseString(const std::wstring& s, size_t& i, std::wstring& out)
{
    if (i >= s.size() || s[i] != L'"') return false;
    ++i;
    out.clear();
    while (i < s.size())
    {
        wchar_t c = s[i++];
        if (c == L'"') return true;
        if (c != L'\\')
        {
            out.push_back(c);
            continue;
        }
        if (i >= s.size()) return false;
        wchar_t esc = s[i++];
        switch (esc)
        {
        case L'"':  out.push_back(L'"');  break;
        case L'\\': out.push_back(L'\\'); break;
        case L'/':  out.push_back(L'/');  break;
        case L'b':  out.push_back(L'\b'); break;
        case L'f':  out.push_back(L'\f'); break;
        case L'n':  out.push_back(L'\n'); break;
        case L'r':  out.push_back(L'\r'); break;
        case L't':  out.push_back(L'\t'); break;
        case L'u':
        {
            if (i + 4 > s.size()) return false;
            int v = 0;
            for (int k = 0; k < 4; ++k)
            {
                int h = HexVal(s[i + k]);
                if (h < 0) return false;
                v = v * 16 + h;
            }
            i += 4;
            out.push_back((wchar_t)v);
            break;
        }
        default:
            return false;
        }
    }
    return false;
}

static bool ParseValue(const std::wstring& s, size_t& i, JsonValue& out);

static bool ParseArray(const std::wstring& s, size_t& i, JsonValue& out)
{
    out.type = JsonValue::Arr;
    ++i;                                    // [
    SkipWs(s, i);
    if (i < s.size() && s[i] == L']') { ++i; return true; }
    while (i < s.size())
    {
        JsonValue item;
        if (!ParseValue(s, i, item)) return false;
        out.arr.push_back(std::move(item));
        SkipWs(s, i);
        if (i < s.size() && s[i] == L',') { ++i; SkipWs(s, i); continue; }
        if (i < s.size() && s[i] == L']') { ++i; return true; }
        return false;
    }
    return false;
}

static bool ParseObject(const std::wstring& s, size_t& i, JsonValue& out)
{
    out.type = JsonValue::Obj;
    ++i;                                    // {
    SkipWs(s, i);
    if (i < s.size() && s[i] == L'}') { ++i; return true; }
    while (i < s.size())
    {
        SkipWs(s, i);
        std::wstring key;
        if (!ParseString(s, i, key)) return false;
        SkipWs(s, i);
        if (i >= s.size() || s[i] != L':') return false;
        ++i;
        SkipWs(s, i);
        JsonValue val;
        if (!ParseValue(s, i, val)) return false;
        out.obj.push_back({ key, std::move(val) });
        SkipWs(s, i);
        if (i < s.size() && s[i] == L',') { ++i; continue; }
        if (i < s.size() && s[i] == L'}') { ++i; return true; }
        return false;
    }
    return false;
}

static bool ParseValue(const std::wstring& s, size_t& i, JsonValue& out)
{
    SkipWs(s, i);
    if (i >= s.size()) return false;

    wchar_t c = s[i];
    if (c == L'{') return ParseObject(s, i, out);
    if (c == L'[') return ParseArray(s, i, out);
    if (c == L'"')
    {
        out.type = JsonValue::Str;
        return ParseString(s, i, out.str);
    }
    if (s.compare(i, 4, L"true") == 0)
    {
        out.type = JsonValue::Bool;
        out.b    = true;
        i += 4;
        return true;
    }
    if (s.compare(i, 5, L"false") == 0)
    {
        out.type = JsonValue::Bool;
        out.b    = false;
        i += 5;
        return true;
    }
    if (s.compare(i, 4, L"null") == 0)
    {
        out.type = JsonValue::Null;
        i += 4;
        return true;
    }

    // 数字
    const wchar_t* begin = s.c_str() + i;
    wchar_t* end = nullptr;
    double v = wcstod(begin, &end);
    if (end == begin) return false;
    out.type = JsonValue::Num;
    out.num  = v;
    i += (size_t)(end - begin);
    return true;
}

bool JsonParse(const std::wstring& text, JsonValue* out)
{
    if (!out) return false;
    size_t i = 0;
    // 某些编辑器会在开头留 BOM
    if (!text.empty() && text[0] == 0xFEFF) i = 1;
    if (!ParseValue(text, i, *out)) return false;
    SkipWs(text, i);
    return true;
}

const JsonValue* JsonValue::Get(const wchar_t* key) const
{
    if (type != Obj || !key) return nullptr;
    for (const auto& kv : obj)
    {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

const JsonValue* JsonValue::At(size_t index) const
{
    if (type != Arr || index >= arr.size()) return nullptr;
    return &arr[index];
}

size_t JsonValue::Size() const
{
    if (type == Arr) return arr.size();
    if (type == Obj) return obj.size();
    return 0;
}

std::wstring JsonEscape(const std::wstring& s)
{
    std::wstring out;
    out.reserve(s.size() + 16);
    for (wchar_t c : s)
    {
        switch (c)
        {
        case L'"':  out += L"\\\""; break;
        case L'\\': out += L"\\\\"; break;
        case L'\n': out += L"\\n";  break;
        case L'\r': out += L"\\r";  break;
        case L'\t': out += L"\\t";  break;
        case L'\b': out += L"\\b";  break;
        case L'\f': out += L"\\f";  break;
        default:
            if (c < 0x20)
            {
                wchar_t buf[8];
                _snwprintf(buf, 8, L"\\u%04x", (unsigned)c);
                buf[7] = L'\0';
                out += buf;
            }
            else
            {
                out.push_back(c);
            }
            break;
        }
    }
    return out;
}
