PUSHD "%~dp0"

SETLOCAL

@IF %ERRORLEVEL% NEQ 0 GOTO HADERROR

set LIBPATH=..\bin
IF NOT EXIST ..\BeefRT\rt\Chars.cpp GOTO SKIPCOPY
set LIBPATH=..\IDE\dist
mkdir src
mkdir src\rt
copy ..\BeefRT\rt\* src\rt\
mkdir src\BeefySysLib
copy ..\BeefySysLib\*.h src\BeefySysLib\
copy ..\BeefySysLib\Common.cpp src\BeefySysLib\
mkdir src\BeefySysLib\platform
copy ..\BeefySysLib\platform\* src\BeefySysLib\platform\
mkdir src\BeefySysLib\platform\posix
copy ..\BeefySysLib\platform\posix\* src\BeefySysLib\platform\posix\
mkdir src\BeefySysLib\platform\wasm
copy ..\BeefySysLib\platform\wasm\* src\BeefySysLib\platform\wasm\
mkdir src\BeefySysLib\platform\wasi
copy ..\BeefySysLib\platform\wasi\* src\BeefySysLib\platform\wasi\
mkdir src\BeefySysLib\util
copy ..\BeefySysLib\util\* src\BeefySysLib\util\
mkdir src\BeefySysLib\third_party
mkdir src\BeefySysLib\third_party\utf8proc
copy ..\BeefySysLib\third_party\utf8proc\* src\BeefySysLib\third_party\utf8proc
mkdir src\BeefySysLib\third_party\stb
copy ..\BeefySysLib\third_party\stb\* src\BeefySysLib\third_party\stb
mkdir src\BeefySysLib\third_party\putty
copy ..\BeefySysLib\third_party\putty\* src\BeefySysLib\third_party\putty
:SKIPCOPY

REM Emits the WASI preview1 (wasm32-wasip1) runtime each project links:
REM   Beef042RT32_wasi.a      optimized (-O2)
REM   Beef042RT32_wasi_d.a    debug (-O0 -g)
REM WASI preview1 has no threads, so there is no pthread variant.
REM The toolchain is %WASI_SDK_PATH%\bin if WASI_SDK_PATH is set, else clang/clang++/llvm-ar on PATH.
REM build_wasi.bat          build both
REM build_wasi.bat release  build the optimized one only
REM build_wasi.bat debug    build the debug one only
REM build_wasi.bat setup    stage the sources only
IF "%1" EQU "setup" GOTO SUCCESS
IF "%1" EQU "" GOTO FINDTOOLS
IF "%1" EQU "release" GOTO FINDTOOLS
IF "%1" EQU "debug" GOTO FINDTOOLS
@ECHO usage: build_wasi.bat [release ^| debug ^| setup]
@POPD
@EXIT /b 1

:FINDTOOLS
set TOOLBIN=
IF "%WASI_SDK_PATH%" EQU "" GOTO CHECKTOOLS
IF EXIST "%WASI_SDK_PATH%\bin\clang++.exe" GOTO SDKTOOLS
@ECHO error: WASI_SDK_PATH is '%WASI_SDK_PATH%', but it has no bin\clang++.exe
GOTO HADERROR
:SDKTOOLS
set TOOLBIN=%WASI_SDK_PATH%\bin\
:CHECKTOOLS
@ECHO #include ^<unistd.h^> > obj_check.cpp
"%TOOLBIN%clang++" --target=wasm32-wasip1 -fsyntax-only obj_check.cpp
@IF %ERRORLEVEL% NEQ 0 GOTO NOTOOLS
"%TOOLBIN%llvm-ar" --version > NUL
@IF %ERRORLEVEL% NEQ 0 GOTO NOTOOLS
del obj_check.cpp
REM Absolute, since each kind compiles from inside its own object directory
for %%I in ("%LIBPATH%") do set "LIBPATH=%%~fI"
IF "%1" EQU "debug" GOTO BUILDDEBUG

:BUILDRELEASE
call :BUILDKIND "-O2" ""
@IF %ERRORLEVEL% NEQ 0 GOTO HADERROR
IF "%1" EQU "release" GOTO SUCCESS
:BUILDDEBUG
call :BUILDKIND "-O0 -g" "_d"
@IF %ERRORLEVEL% NEQ 0 GOTO HADERROR

:SUCCESS
@ECHO SUCCESS!
@POPD
@EXIT /b 0

:NOTOOLS
del obj_check.cpp
@ECHO error: no usable wasi-sdk: set WASI_SDK_PATH to a wasi-sdk install (https://github.com/WebAssembly/wasi-sdk),
@ECHO   or put a clang/clang++/llvm-ar that can target wasm32-wasip1 on PATH

:HADERROR
@ECHO =================FAILED=================
@POPD
@EXIT /b 1

REM Builds one kind: %1 = compile flags, %2 = archive name suffix. Each kind has its own objects,
REM apart from build_wasm.bat's. Single-threaded and without exceptions or RTTI: no -pthread, so atomics
REM and thread-locals compile to plain memory accesses and the module needs no shared memory.
:BUILDKIND
IF EXIST obj\wasi%~2 rmdir /s /q obj\wasi%~2
mkdir obj\wasi%~2
pushd obj\wasi%~2
call "%TOOLBIN%clang" --target=wasm32-wasip1 ..\..\src\rt\zmij.c ..\..\src\BeefySysLib\third_party\utf8proc\utf8proc.c ..\..\src\BeefySysLib\third_party\putty\wildcard.c -I..\..\src\ -I..\..\src\BeefySysLib -I..\..\src\BeefySysLib\platform\wasi %~1 -DBF_DISABLE_FFI -fno-exceptions -Wno-multichar -Wno-invalid-offsetof -c
@IF %ERRORLEVEL% NEQ 0 GOTO BUILDKINDFAILED
call "%TOOLBIN%clang++" --target=wasm32-wasip1 ..\..\src\rt\Chars.cpp ..\..\src\rt\Math.cpp ..\..\src\rt\Object.cpp ..\..\src\rt\Thread.cpp ..\..\src\rt\Internal.cpp ..\..\src\BeefySysLib\platform\wasi\WasiCommon.cpp ..\..\src\BeefySysLib\Common.cpp ..\..\src\BeefySysLib\util\String.cpp ..\..\src\BeefySysLib\util\Hash.cpp ..\..\src\BeefySysLib\util\UTF8.cpp -I..\..\src\ -I..\..\src\BeefySysLib -I..\..\src\BeefySysLib\platform\wasi %~1 -DBF_DISABLE_FFI -fno-exceptions -Wno-multichar -Wno-invalid-offsetof -fno-rtti -c
@IF %ERRORLEVEL% NEQ 0 GOTO BUILDKINDFAILED
IF EXIST "%LIBPATH%\Beef042RT32_wasi%~2.a" del "%LIBPATH%\Beef042RT32_wasi%~2.a"
call "%TOOLBIN%llvm-ar" rcs "%LIBPATH%\Beef042RT32_wasi%~2.a" Common.o Internal.o Chars.o Math.o Object.o String.o Thread.o Hash.o UTF8.o utf8proc.o wildcard.o WasiCommon.o zmij.o
@IF %ERRORLEVEL% NEQ 0 GOTO BUILDKINDFAILED
popd
@EXIT /b 0
:BUILDKINDFAILED
popd
@EXIT /b 1
