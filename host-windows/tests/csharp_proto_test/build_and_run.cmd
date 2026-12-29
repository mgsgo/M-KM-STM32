@echo off
rem SPDX-License-Identifier: MIT
rem Copyright (c) 2026 mgsgo
rem Builds and runs the UsbKmHost protocol test with the C# compiler that ships with Windows.
setlocal
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
set "HERE=%~dp0"
set "SRC=%HERE%..\..\src"
if not exist "%CSC%" (
  echo csc.exe not found: %CSC%
  exit /b 1
)
if not exist "%HERE%bin" mkdir "%HERE%bin"
"%CSC%" /nologo /target:exe /platform:x64 /codepage:65001 /warn:4 /optimize+ ^
  /reference:System.Windows.Forms.dll ^
  /out:"%HERE%bin\ProtoTest.exe" ^
  "%HERE%ProtoTest.cs" ^
  "%SRC%\WireProtocol.cs" "%SRC%\ScanTable.cs" "%SRC%\KeyboardReport.cs" ^
  "%SRC%\MouseAccumulator.cs" "%SRC%\HotkeySpec.cs" ^
  "%SRC%\MasterChannel.cs" "%SRC%\WinApi.cs" "%SRC%\DeviceScan.cs" "%SRC%\DiagLog.cs"
if errorlevel 1 exit /b 1
"%HERE%bin\ProtoTest.exe"
exit /b %errorlevel%
