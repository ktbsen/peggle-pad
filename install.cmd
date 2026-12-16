@echo off
rem peggle-pad: dobbeltklikk for aa installere. "install.cmd -Uninstall" fjerner det igjen.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
