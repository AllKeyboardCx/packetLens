# Unit tests: filter engine + CSV writers + pcap/pcapng reader + session table.
# Usage:  powershell -ExecutionPolicy Bypass -File test.ps1
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
New-Item -ItemType Directory -Force -Path 'build' | Out-Null

$gxx = 'C:\msys64\mingw64\bin\g++.exe'
$common = @(
  '-std=c++20', '-O1', '-g',
  '-DUNICODE', '-D_UNICODE', '-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX',
  '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00', '-DNTDDI_VERSION=0x0A000000',
  '-finput-charset=UTF-8', '-fexec-charset=UTF-8',
  '-Wall', '-Wextra', '-Wno-cast-function-type'
)

& $gxx @common 'tests/filter_test.cpp' 'src/core/Filter.cpp' 'src/core/CsvExport.cpp' 'src/net/Services.cpp' 'src/core/Addr.cpp' `
  '-o' 'build/tests.exe' `
  '-lcomdlg32', '-lole32', '-luuid', '-luser32', '-lgdi32', '-lws2_32'
if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
& 'build/tests.exe'
if ($LASTEXITCODE -ne 0) { throw 'filter/csv tests failed' }

& $gxx @common 'tests/file_test.cpp' 'src/net/PcapFile.cpp' 'src/net/FrameParser.cpp' 'src/core/SessionTable.cpp' 'src/core/Addr.cpp' `
  '-o' 'build/file_test.exe' `
  '-lws2_32'
if ($LASTEXITCODE -ne 0) { throw 'file test build failed' }
& 'build/file_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'pcap/session tests failed' }


& $gxx @common 'tests/frame_detail_test.cpp' 'src/net/FrameDetail.cpp' 'src/core/PayloadStore.cpp' 'src/core/Addr.cpp' `
  '-o' 'build/frame_detail_test.exe' `
  '-pthread'
if ($LASTEXITCODE -ne 0) { throw 'frame detail test build failed' }
& 'build/frame_detail_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'frame detail tests failed' }


& $gxx @common 'tests/bpf_test.cpp' 'src/net/PcapApi.cpp' `
  '-o' 'build/bpf_test.exe' `
  '-lws2_32'
if ($LASTEXITCODE -ne 0) { throw 'bpf test build failed' }
& 'build/bpf_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'bpf tests failed' }


& $gxx @common 'tests/parser6_test.cpp' 'src/net/FrameParser.cpp' 'src/core/Addr.cpp' `
  '-o' 'build/parser6_test.exe' `
  '-pthread'
if ($LASTEXITCODE -ne 0) { throw 'ipv6 parser test build failed' }
& 'build/parser6_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'ipv6 parser tests failed' }


& $gxx @common 'tests/summary_test.cpp' 'src/core/SummaryExport.cpp' `
  '-o' 'build/summary_test.exe' `
  '-lshell32'
if ($LASTEXITCODE -ne 0) { throw 'summary test build failed' }
& 'build/summary_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'summary tests failed' }


& $gxx @common 'tests/filter_expr_test.cpp' 'src/core/FilterExpr.cpp' 'src/core/Filter.cpp' 'src/core/Addr.cpp' `
  '-o' 'build/filter_expr_test.exe' `
  '-lws2_32'
if ($LASTEXITCODE -ne 0) { throw 'filter expr test build failed' }
& 'build/filter_expr_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'filter expr tests failed' }

& $gxx @common 'tests/menu_test.cpp' `
  '-o' 'build/menu_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'menu test build failed' }
& 'build/menu_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'menu tests failed' }

& $gxx @common 'tests/pcap_writer_test.cpp' 'src/core/PcapWriter.cpp' 'src/core/PcapExport.cpp' 'src/core/PayloadStore.cpp' 'src/net/PcapFile.cpp' `
  '-o' 'build/pcap_writer_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'pcap writer test build failed' }
& 'build/pcap_writer_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'pcap writer tests failed' }

& $gxx @common 'tests/timeline_test.cpp' 'src/core/Timeline.cpp' `
  '-o' 'build/timeline_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'timeline test build failed' }
& 'build/timeline_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'timeline tests failed' }

& $gxx @common 'tests/prefs_test.cpp' 'src/core/Prefs.cpp' `
  '-o' 'build/prefs_test.exe' `
  '-ladvapi32'
if ($LASTEXITCODE -ne 0) { throw 'prefs test build failed' }
& 'build/prefs_test.exe'
if ($LASTEXITCODE -ne 0) { throw 'prefs tests failed' }

Write-Host 'OK -> all tests passed'