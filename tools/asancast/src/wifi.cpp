// 阿三投屏 - 当前 WiFi 查询（WLAN API，系统自带 wlanapi.dll，零第三方库）
//
// 为什么需要：手机和电脑必须连在同一个 WiFi 下才能投屏。用户经常卡在"电脑连的是哪个网、
// 密码是多少"这一步，所以界面上直接把当前 WiFi 名称和密码显示出来，并给一张 WiFi 二维码，
// 手机相机扫一下就连上了，不用手打。
//
// 取密码的原理和 netsh wlan show profile name="X" key=clear 一样：读当前连接接口对应的
// 用户配置文件，要求返回明文密钥（WLAN_PROFILE_GET_PLAINTEXT_KEY）。
// 只能读到本机连过并保存过的网络，读不到没连过的。
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include "common.h"
#include <wlanapi.h>

namespace {

// 从 profile XML 里取一个标签的文本，如 <keyMaterial>abc</keyMaterial>
std::string XmlTag(const std::string& xml, const char* tag)
{
    std::string open = "<";
    open += tag;
    open += ">";
    std::string close = "</";
    close += tag;
    close += ">";

    size_t a = xml.find(open);
    if (a == std::string::npos) return std::string();
    a += open.size();
    size_t b = xml.find(close, a);
    if (b == std::string::npos) return std::string();
    return xml.substr(a, b - a);
}

}  // namespace

bool WifiQueryCurrent(WifiInfo* out)
{
    if (!out) return false;
    out->connected = false;
    out->hasKey = false;
    out->ssid.clear();
    out->password.clear();
    out->auth.clear();

    DWORD ver = 0;
    HANDLE h = nullptr;
    if (WlanOpenHandle(2, nullptr, &ver, &h) != ERROR_SUCCESS || !h) return false;

    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(h, nullptr, &list) != ERROR_SUCCESS || !list) {
        WlanCloseHandle(h, nullptr);
        return false;
    }

    bool found = false;
    for (DWORD i = 0; i < list->dwNumberOfItems && !found; ++i) {
        const WLAN_INTERFACE_INFO* ii = &list->InterfaceInfo[i];
        if (ii->isState != wlan_interface_state_connected) continue;

        DWORD sz = 0;
        WLAN_OPCODE_VALUE_TYPE vt = wlan_opcode_value_type_invalid;
        PWLAN_CONNECTION_ATTRIBUTES attr = nullptr;
        if (WlanQueryInterface(h, (const GUID*)&ii->InterfaceGuid,
                               wlan_intf_opcode_current_connection,
                               nullptr, &sz, (PVOID*)&attr, &vt) != ERROR_SUCCESS || !attr) {
            continue;
        }

        DWORD n = attr->wlanAssociationAttributes.dot11Ssid.uSSIDLength;
        if (n > DOT11_SSID_MAX_LENGTH) n = DOT11_SSID_MAX_LENGTH;
        // SSID 在 Windows 里按 UTF-8 存，中文热点直接当 UTF-8 用
        out->ssid.assign((const char*)attr->wlanAssociationAttributes.dot11Ssid.ucSSID, n);
        out->connected = true;
        WlanFreeMemory(attr);
        found = true;

        // 取 profile 明文密钥
        std::wstring wname = Widen(out->ssid);
        LPWSTR xml = nullptr;
        DWORD flags = WLAN_PROFILE_GET_PLAINTEXT_KEY;
        DWORD reason = 0;
        DWORD rc = WlanGetProfile(h, (const GUID*)&ii->InterfaceGuid, wname.c_str(),
                                  nullptr, &xml, &flags, &reason);
        if (rc == ERROR_SUCCESS && xml) {
            std::string xs = Narrow(xml);
            out->password = XmlTag(xs, "keyMaterial");
            out->auth = XmlTag(xs, "authentication");
            out->hasKey = !out->password.empty();
            WlanFreeMemory(xml);
        } else {
            WriteLogA("wifi: WlanGetProfile failed (need admin?)");
        }
    }

    WlanFreeMemory(list);
    WlanCloseHandle(h, nullptr);

    if (found) {
        char line[512];
        sprintf_s(line, sizeof(line), "wifi: ssid=%s auth=%s key=%s",
                  out->ssid.c_str(),
                  out->auth.empty() ? "?" : out->auth.c_str(),
                  out->hasKey ? "(read ok)" : "(not readable)");
        WriteLogA(line);
    }
    return found;
}

// 电脑现在插网线、没连无线时，把本机保存过的 WiFi 列出来 —— 手机连上其中任意一个，
// 也能和电脑处在同一个局域网里。返回写入 out 的条数。
int WifiListSaved(WifiInfo* out, int max)
{
    if (!out || max <= 0) return 0;

    DWORD ver = 0;
    HANDLE h = nullptr;
    if (WlanOpenHandle(2, nullptr, &ver, &h) != ERROR_SUCCESS || !h) return 0;

    PWLAN_INTERFACE_INFO_LIST ifs = nullptr;
    if (WlanEnumInterfaces(h, nullptr, &ifs) != ERROR_SUCCESS || !ifs) {
        WlanCloseHandle(h, nullptr);
        return 0;
    }

    int count = 0;
    for (DWORD i = 0; i < ifs->dwNumberOfItems; ++i) {
        PWLAN_PROFILE_INFO_LIST pl = nullptr;
        if (WlanGetProfileList(h, (const GUID*)&ifs->InterfaceInfo[i].InterfaceGuid,
                               nullptr, &pl) != ERROR_SUCCESS || !pl) {
            continue;
        }

        for (DWORD k = 0; k < pl->dwNumberOfItems && count < max; ++k) {
            std::string name = Narrow(pl->ProfileInfo[k].strProfileName);
            if (name.empty()) continue;

            // 多张无线网卡会重复列出同一个配置，按名字去重
            bool dup = false;
            for (int q = 0; q < count; ++q) {
                if (out[q].ssid == name) { dup = true; break; }
            }
            if (dup) continue;

            LPWSTR xml = nullptr;
            DWORD flags = WLAN_PROFILE_GET_PLAINTEXT_KEY;
            DWORD reason = 0;
            std::string key;
            if (WlanGetProfile(h, (const GUID*)&ifs->InterfaceInfo[i].InterfaceGuid,
                               pl->ProfileInfo[k].strProfileName, nullptr,
                               &xml, &flags, &reason) == ERROR_SUCCESS && xml) {
                std::string xs = Narrow(xml);
                key = XmlTag(xs, "keyMaterial");
                WlanFreeMemory(xml);
            }
            // 取不到明文（非管理员）或开放网络也照列，界面上标出来，不再是"干脆不显示"

            WifiInfo& w = out[count++];
            w.connected = false;
            w.hasKey = !key.empty();
            w.ssid = name;
            w.password = key;
            w.auth.clear();
        }
        WlanFreeMemory(pl);
    }

    WlanFreeMemory(ifs);
    WlanCloseHandle(h, nullptr);
    return count;
}
