@echo off
title Lang.mpr & Client Text Editor (MU Online S22)
python "%~dp0lang_mpr_editor.py" gui
if errorlevel 1 pause
