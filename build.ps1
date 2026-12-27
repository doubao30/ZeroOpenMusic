# 构建 Zero Open Music（Qt6 + CMake + Ninja + MinGW）
#
# 用法：
#   .\build.ps1              # Release 构建（版本号取自 VERSION 文件）
#   .\build.ps1 -Clean       # 清掉 build 目录后全量构建
#   .\build.ps1 -Run         # 构建后启动

[CmdletBinding()]
param(
    [switch]$Run,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$version = (Get-Content (Join-Path $root 'VERSION.txt') -TotalCount 1).Trim()
Write-Host "[*] 版本号：$version" -ForegroundColor Cyan

# ---------------------------------------------------------------- 工具链定位
$qtRoot = 'G:\lang\Qt'
if (-not (Test-Path $qtRoot)) {
    foreach ($candidate in @('C:\Qt', 'D:\Qt', 'E:\Qt', 'F:\Qt')) {
        if (Test-Path $candidate) { $qtRoot = $candidate; break }
    }
}
$qtVersion = '6.12.0'
$qtKit = Join-Path $qtRoot "$qtVersion\mingw_64"
$mingw = Join-Path $qtRoot 'Tools\mingw1310_64\bin'
$cmake = Join-Path $qtRoot 'Tools\CMake_64\bin\cmake.exe'
$ninjaDir = Join-Path $qtRoot 'Tools\Ninja'

foreach ($required in @($cmake, (Join-Path $mingw 'g++.exe'), $ninjaDir,
                        (Join-Path $qtKit 'bin\qmake.exe'))) {
    if (-not (Test-Path $required)) {
        throw "找不到构建组件: $required。请检查 Qt 安装路径（build.ps1 顶部的 `$qtRoot）。"
    }
}

$env:PATH = "$mingw;$($qtKit)\bin;$ninjaDir;$(Split-Path $cmake);$env:PATH"
$env:CC = Join-Path $mingw 'gcc.exe'
$env:CXX = Join-Path $mingw 'g++.exe'

$buildDir = Join-Path $root 'build'
$cacheFile = Join-Path $buildDir 'CMakeCache.txt'

if ($Clean -and (Test-Path $buildDir)) {
    Write-Host '[*] 清理 build 目录…' -ForegroundColor DarkGray
    Remove-Item -Recurse -Force $buildDir
}

# ------------------------------------------------------------------- 配置
# 每次都执行一次配置，确保 VERSION.txt 的改动同步进 exe 版本资源与 APP_VERSION
Write-Host '[*] 配置（同步 VERSION.txt）…' -ForegroundColor Cyan
$ninjaExe = Join-Path $ninjaDir 'ninja.exe'
& $cmake -S $root -B $buildDir -G Ninja `
    "-DCMAKE_BUILD_TYPE=Release" `
    "-DCMAKE_PREFIX_PATH=$qtKit" `
    "-DCMAKE_MAKE_PROGRAM=$ninjaExe"
if ($LASTEXITCODE -ne 0) { throw "CMake 配置失败（exit $LASTEXITCODE）" }

# ------------------------------------------------------------------- 编译
Write-Host '[*] 编译…' -ForegroundColor Cyan
& $cmake --build $buildDir
if ($LASTEXITCODE -ne 0) { throw "编译失败（exit $LASTEXITCODE）" }

$exe = Join-Path $buildDir 'Zero Open Music.exe'
Write-Host "[√] 构建完成: $exe" -ForegroundColor Green

# ------------------------------------------------------------- 解密组件（DLL）
# QQMusicCommon.dll 等由本机 QQ 音乐自带；从注册表安装目录复制到宿主旁边
$hostDir = Join-Path $buildDir 'OpenQQmusic'
if (Test-Path $hostDir) {
    $dllNames = @('QQMusicCommon.dll', 'CommonFunction.dll', 'VMProtectSDK32.dll')
    $missing = @($dllNames | Where-Object { -not (Test-Path (Join-Path $hostDir $_)) })
    if ($missing.Count -gt 0) {
        $qqDir = $null
        foreach ($regKey in @(
                'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\QQMusic',
                'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\QQMusic',
                'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\QQMusic')) {
            if (Test-Path $regKey) {
                $loc = (Get-ItemProperty $regKey -ErrorAction SilentlyContinue).InstallLocation
                if ($loc -and (Test-Path $loc)) { $qqDir = $loc; break }
            }
        }
        if ($qqDir) {
            foreach ($name in $missing) {
                $from = Join-Path $qqDir $name
                if (Test-Path $from) {
                    Copy-Item $from (Join-Path $hostDir $name) -Force
                    Write-Host "[*] 复制解密组件: $name" -ForegroundColor DarkGray
                }
            }
        }
        $still = @($dllNames | Where-Object { -not (Test-Path (Join-Path $hostDir $_)) })
        if ($still.Count -gt 0) {
            Write-Host "[!] 还缺少解密组件: $($still -join ', ')。运行时若已安装 QQ 音乐会自动补齐。" -ForegroundColor Yellow
        }
    }
}

# ------------------------------------------------------------- 部署运行库
if (Test-Path $exe) {
    $deployStamp = Join-Path $buildDir 'qt-deployed.txt'
    if (-not (Test-Path $deployStamp)) {
        Write-Host '[*] 复制 Qt 运行库（windeployqt，含 QML 模块）…' -ForegroundColor DarkGray
        $windeployqt = Join-Path $qtKit 'bin\windeployqt.exe'
        if (Test-Path $windeployqt) {
            & $windeployqt --no-translations --no-compiler-runtime --no-opengl-sw `
                --qmldir "$root\qml" $exe | Out-Null
            'deployed' | Set-Content $deployStamp
        }
        foreach ($dll in @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')) {
            $from = Join-Path $mingw $dll
            $to = Join-Path $buildDir $dll
            if ((Test-Path $from) -and -not (Test-Path $to)) {
                Copy-Item $from $to
            }
        }
    }
}

if ($Run) {
    Start-Process -FilePath $exe
}