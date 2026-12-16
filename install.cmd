@echo off
rem peggle-pad: double-click to install. "install.cmd -Uninstall" removes it again.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
