#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "FrameStore.h"
#include "SessionTable.h"

namespace pl {

std::wstring FrameTimeText(uint64_t tsMicros);
std::wstring ProtoText(uint8_t proto);

// Writes UTF-8 with BOM: time,direction,src_ip,src_port,dst_ip,dst_port,protocol,length
bool WriteFramesCsv(const std::wstring& path, const std::vector<StoredFrame>& rows, std::wstring& err);

// Sessions: a_ip,a_port,b_ip,b_port,protocol,packets,bytes,duration_s,first_time,last_time
bool WriteSessionsCsv(const std::wstring& path, const std::vector<SessionRow>& rows, std::wstring& err);
bool ExportSessionsDialog(HWND owner, const std::vector<SessionRow>& rows, std::wstring& savedPath, std::wstring& err);

// Shows a save dialog; returns false with empty err when the user cancels.
bool ExportFramesDialog(HWND owner, const std::vector<StoredFrame>& rows, std::wstring& savedPath, std::wstring& err);

}  // namespace pl
