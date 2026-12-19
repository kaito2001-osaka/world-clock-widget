@echo off
REM Build and run the render benchmark (WorldClockBench).
REM   run_bench.cmd                  per-phase timing table
REM   run_bench.cmd --frames 300     more frames per row
REM   run_bench.cmd --write-golden   save reference frames to build\golden
REM   run_bench.cmd --check-golden   compare against them byte for byte
REM   run_bench.cmd --check-incremental  incremental frames vs full redraws
REM   run_bench.cmd --check-format-failure  the last frame survives a font failure
REM   run_bench.cmd --check-release  graphics released while hidden rebuild the same frames
REM   run_bench.cmd --measure-release analog  private bytes one release frees
REM   run_bench.cmd --measure-trim digital   private bytes the trim after a full redraw frees
REM   run_bench.cmd --measure-face-cache large  private bytes and render time of a minute-tick analog panel
setlocal
set VC=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat
set CMAKE=C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe
set NINJA=C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe

call "%VC%" >nul
if %errorlevel% neq 0 ( echo vcvars failed & exit /b 1 )

"%CMAKE%" -S "%~dp0src\clock" -B "%~dp0build\clock" -G Ninja ^
  -DCMAKE_MAKE_PROGRAM="%NINJA%" -DCMAKE_BUILD_TYPE=Release -DWORLDCLOCK_BUILD_BENCH=ON
if %errorlevel% neq 0 ( echo configure failed & exit /b 1 )

"%CMAKE%" --build "%~dp0build\clock" --target WorldClockBench
if %errorlevel% neq 0 ( echo build failed & exit /b 1 )

REM Goldens live outside build\clock so wiping the build tree keeps them.
REM A later --golden-dir on the command line overrides this one.
"%~dp0build\clock\bench\WorldClockBench.exe" --golden-dir "%~dp0build\golden" %*
if %errorlevel% neq 0 ( echo BENCH FAILED & exit /b 1 )
endlocal
