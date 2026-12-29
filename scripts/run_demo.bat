@echo off
rem 以演示沙盒模式启动云净清理：所有扫描与清理都只发生在 demo_sandbox 内，不会触碰真实 C 盘。
rem 首次使用请先生成沙盒：python scripts\make_demo_sandbox.py
setlocal
set "ROOT=%~dp0.."
set "SANDBOX=%ROOT%\demo_sandbox"
if not exist "%SANDBOX%\Windows" (
    echo [提示] 未找到演示沙盒 "%SANDBOX%"
    echo        请先在项目根目录运行: python scripts\make_demo_sandbox.py
    pause
    exit /b 1
)
if exist "%ROOT%\dist\CloudClean\CloudClean.exe" (
    start "" "%ROOT%\dist\CloudClean\CloudClean.exe" --sandbox-root "%SANDBOX%" --auto-expand
    exit /b 0
)
set "PATH=D:\software\Qt_online\6.12.0\mingw_64\bin;%PATH%"
start "" "%ROOT%\bin\CloudClean.exe" --sandbox-root "%SANDBOX%" --auto-expand
