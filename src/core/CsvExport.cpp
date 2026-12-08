#include "CsvExport.h"
#include "Addr.h"
#include "Util.h"
#include "Filter.h"
#include "../net/Services.h"
#include "Util.h"
#include <commdlg.h>
#include <cstdio>
#include <ctime>

namespace pl {

namespace {

std::string ToUtf8(const std::wstring& text) { return NarrowUtf8(text); }

}  // namespace

std::wstring FrameTimeText(uint64_t tsMicros) {
    const time_t seconds = static_cast<time_t>(tsMicros / 1000000ull);
    const unsigned millis = static_cast<unsigned>((tsMicros / 1000ull) % 1000ull);
    struct tm parts {};
    localtime_s(&parts, &seconds);
    wchar_t buf[40];
    std::swprintf(buf, 40, L"%04d-%02d-%02d %02d:%02d:%02d.%03u", parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday,
                  parts.tm_hour, parts.tm_min, parts.tm_sec, millis);
    return buf;
}

std::wstring ProtoText(uint8_t proto) {
    switch (proto) {
        case 6: return L"TCP";
        case 17: return L"UDP";
        case 1: return L"ICMP";
        default: return L"OTHER";
    }
}

bool WriteFramesCsv(const std::wstring& path, const std::vector<StoredFrame>& rows, std::wstring& err) {
    FILE* file = nullptr;
    if (::_wfopen_s(&file, path.c_str(), L"wb") != 0 || !file) {
        err = L"无法写入文件：" + path;
        return false;
    }

    std::string out;
    out.reserve(rows.size() * 72 + 128);
    out += "\xEF\xBB\xBF";
    out += "time,direction,src_ip,src_port,dst_ip,dst_port,protocol,length,vlan\r\n";
    for (const StoredFrame& row : rows) {
        out += ToUtf8(FrameTimeText(row.tsMicros));
        out += row.outbound ? ",up," : ",down,";
        out += ToUtf8(IpText(row.src));
        out += ',';
        out += std::to_string(row.srcPort);
        out += ',';
        out += ToUtf8(IpText(row.dst));
        out += ',';
        out += std::to_string(row.dstPort);
        out += ',';
        out += ToUtf8(ProtoText(row.proto));
        out += ',';
        out += std::to_string(row.len);
        out += ',';
        out += row.vlan ? std::to_string(row.vlanId) : std::string("-");
        out += "\r\n";
    }

    const size_t written = std::fwrite(out.data(), 1, out.size(), file);
    std::fclose(file);
    if (written != out.size()) {
        err = L"写入不完整，磁盘可能已满";
        return false;
    }
    err.clear();
    return true;
}

bool ExportFramesDialog(HWND owner, const std::vector<StoredFrame>& rows, std::wstring& savedPath, std::wstring& err) {
    savedPath.clear();
    err.clear();

    SYSTEMTIME st {};
    ::GetLocalTime(&st);
    wchar_t defaultName[MAX_PATH];
    std::swprintf(defaultName, MAX_PATH, L"packetlens_%04d%02d%02d_%02d%02d%02d.csv", st.wYear, st.wMonth, st.wDay,
                  st.wHour, st.wMinute, st.wSecond);

    wchar_t file[MAX_PATH];
    wcsncpy(file, defaultName, MAX_PATH - 1);
    file[MAX_PATH - 1] = L'\0';

    OPENFILENAMEW ofn {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"CSV 文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.lpstrTitle = L"导出报文数据";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;

    if (!::GetSaveFileNameW(&ofn)) return false;  // cancelled
    savedPath = file;
    return WriteFramesCsv(savedPath, rows, err);
}


namespace {

bool AskCsvPath(HWND owner, const wchar_t* title, const wchar_t* prefix, std::wstring& savedPath) {
    savedPath.clear();
    SYSTEMTIME st {};
    ::GetLocalTime(&st);
    wchar_t defaultName[MAX_PATH];
    std::swprintf(defaultName, MAX_PATH, L"%s_%04d%02d%02d_%02d%02d%02d.csv", prefix, st.wYear, st.wMonth, st.wDay,
                  st.wHour, st.wMinute, st.wSecond);

    wchar_t file[MAX_PATH];
    wcsncpy(file, defaultName, MAX_PATH - 1);
    file[MAX_PATH - 1] = L'\0';

    OPENFILENAMEW ofn {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"CSV 文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"csv";
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!::GetSaveFileNameW(&ofn)) return false;
    savedPath = file;
    return true;
}

}  // namespace

bool WriteSessionsCsv(const std::wstring& path, const std::vector<SessionRow>& rows, std::wstring& err) {
    FILE* file = nullptr;
    if (::_wfopen_s(&file, path.c_str(), L"wb") != 0 || !file) {
        err = L"无法写入文件：" + path;
        return false;
    }
    std::string out;
    out.reserve(rows.size() * 96 + 128);
    out += "\xEF\xBB\xBF";
    out += "a_ip,a_port,b_ip,b_port,protocol,packets,bytes,duration_s,first_time,last_time,service,app,pid\r\n";
    for (const SessionRow& row : rows) {
        const double span = (row.lastTs > row.firstTs) ? static_cast<double>(row.lastTs - row.firstTs) / 1e6 : 0.0;
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.3f", span);
        out += ToUtf8(IpText(row.ipA));
        out += ',';
        out += std::to_string(row.portA);
        out += ',';
        out += ToUtf8(IpText(row.ipB));
        out += ',';
        out += std::to_string(row.portB);
        out += ',';
        out += ToUtf8(ProtoText(row.proto));
        out += ',';
        out += std::to_string(row.packets);
        out += ',';
        out += std::to_string(row.bytes);
        out += ',';
        out += buffer;
        out += ',';
        out += ToUtf8(FrameTimeText(row.firstTs));
        out += ',';
        out += ToUtf8(FrameTimeText(row.lastTs));
        out += ',';
        out += ToUtf8(ServiceLabel(row.portA < row.portB ? row.portA : row.portB, row.proto));
        out += ',';
        out += ToUtf8(row.app);
        out += ',';
        out += std::to_string(row.pid);
        out += "\r\n";
    }
    const size_t written = std::fwrite(out.data(), 1, out.size(), file);
    std::fclose(file);
    if (written != out.size()) {
        err = L"写入不完整，磁盘可能已满";
        return false;
    }
    err.clear();
    return true;
}

bool ExportSessionsDialog(HWND owner, const std::vector<SessionRow>& rows, std::wstring& savedPath, std::wstring& err) {
    err.clear();
    if (!AskCsvPath(owner, L"导出会话数据", L"packetlens_sessions", savedPath)) return false;
    return WriteSessionsCsv(savedPath, rows, err);
}

}  // namespace pl
