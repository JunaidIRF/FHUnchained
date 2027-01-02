@echo off
rem Builds build\OfflineTool.exe with the C# compiler that comes with Windows (.NET 4).
setlocal
cd /d "%~dp0"
if not exist ..\..\build mkdir ..\..\build
"%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /optimize+ /out:..\..\build\OfflineTool.exe /resource:..\..\src\features\prop_table.h,prop_table.h /r:System.Web.Extensions.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:Microsoft.VisualBasic.dll OfflineTool.cs GearGen.cs MovesPage.cs MovesCopy.cs MovesMore.cs LooksPage.cs MapPage.cs ModChooser.cs || exit /b 1
echo Built build\OfflineTool.exe
exit /b 0
