@echo off
set EXEPATH=build\vs2022-debug\Debug\DocxToPdfConverter.exe

if not exist "%EXEPATH%" (
    echo [ERROR] Khong tim thay file thuc thi tai %EXEPATH%
    echo Hay build du an truoc khi chay!
    exit /b 1
)

"%EXEPATH%" --real %*