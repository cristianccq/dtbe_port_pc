@echo off
rem Compila el juego. Funciona desde cualquier carpeta.
set "HERE=%~dp0"
cmake -S "%HERE%." -B "%HERE%build" -G Ninja -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=i686-w64-mingw32-g++ -DCMAKE_ASM_COMPILER=i686-w64-mingw32-gcc
if errorlevel 1 exit /b 1
ninja -C "%HERE%build"
