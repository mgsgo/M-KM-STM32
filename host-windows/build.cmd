@echo off
rem SPDX-License-Identifier: MIT
rem Copyright (c) 2026 mgsgo
rem Builds bin\UsbKmHost.exe with the C# compiler that ships with Windows (.NET Framework 4.8).
rem Works from any current directory; needs no SDK, NuGet or other install.
setlocal
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
set "HERE=%~dp0"
if not exist "%CSC%" (
  echo csc.exe not found: %CSC%
  exit /b 1
)
if not exist "%HERE%bin" mkdir "%HERE%bin"
"%CSC%" /nologo /target:winexe /platform:x64 /codepage:65001 /warn:4 /optimize+ ^
  /win32manifest:"%HERE%app.manifest" /win32icon:"%HERE%res\UsbKmHost.ico" ^
  /reference:System.dll /reference:System.Drawing.dll /reference:System.Windows.Forms.dll ^
  /out:"%HERE%bin\UsbKmHost.exe" ^
  "%HERE%src\*.cs"
if errorlevel 1 (
  echo BUILD FAILED
  exit /b 1
)
echo built %HERE%bin\UsbKmHost.exe
exit /b 0
