@echo off
rem 启动云净清理：优先使用已打包的独立版本 dist\CloudClean\CloudClean.exe，
rem 否则回退到 bin\CloudClean.exe 并把本机 Qt 运行库加入 PATH。
setlocal
set "ROOT=%~dp0.."
if exist "%ROOT%\dist\CloudClean\CloudClean.exe" (
    start "" "%ROOT%\dist\CloudClean\CloudClean.exe" %*
    exit /b 0
)
set "PATH=D:\software\Qt_online\6.12.0\mingw_64\bin;%PATH%"
start "" "%ROOT%\bin\CloudClean.exe" %*
