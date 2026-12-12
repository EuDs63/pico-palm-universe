@echo off
setlocal
chcp 65001 >nul
node.exe "%~dp0serve.mjs" --pico --open
if errorlevel 1 pause
