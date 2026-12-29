@echo off
rem SPDX-License-Identifier: EUPL-1.2
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0flash.ps1" %*
pause
