# pandaX: builds Release and makes a portable folder + zip that runs on a
# clean Windows 10/11 x64 PC (plan 3.5 / stage 6).
#
#   pwsh ci/pandax/package.ps1                 # build + package
#   pwsh ci/pandax/package.ps1 -NoBuild        # package the existing build
#   ... -OutDir <folder> -NoZip                # just refresh a runnable folder
#
# Output: dist/pandaX/ and dist/pandaX-win64-<date>.zip (or -OutDir).
# The Release build runs this after every link (see QtScrcpy/CMakeLists.txt)
# to keep ../pandaX (next to the repo) up to date for testing on phone PCs.
param(
    [string]$QtDir = "C:\Qt\5.15.2\msvc2019_64",
    [switch]$NoBuild,
    [string]$OutDir = "",
    [string]$SourceDir = "",
    [switch]$NoZip,
    [string]$Config = ""
)
$ErrorActionPreference = "Stop"
if ($Config -and $Config -ne "Release") {
    # Only Release builds are deployed (Debug needs the debug Qt DLLs).
    exit 0
}
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$build = Join-Path $root "build\win-x64"
$out = if ($SourceDir) { $SourceDir } else { Join-Path $root "output\x64\Release" }
$dist = Join-Path $root "dist"
$pkg = if ($OutDir) { [IO.Path]::GetFullPath($OutDir) } else { Join-Path $dist "pandaX" }

function Step($text) { Write-Host "==> $text" -ForegroundColor Cyan }

# A running copy locks its files: skip (do not fail the build) and say why.
$running = Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($pkg, [StringComparison]::OrdinalIgnoreCase) }
if ($running) {
    Write-Warning "pandaX $pkg klasöründen çalışıyor; kapatıp yeniden derleyin. Klasör bu sefer güncellenmedi."
    exit 0
}

if (-not $NoBuild) {
    Step "Build (Release)"
    if (-not (Test-Path (Join-Path $build "CMakeCache.txt"))) {
        cmake -S $root -B $build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$QtDir\lib\cmake\Qt5" -DCMAKE_BUILD_TYPE=Release
        if ($LASTEXITCODE) { throw "cmake configure failed" }
    }
    cmake --build $build --config Release -j8
    if ($LASTEXITCODE) { throw "build failed" }
}

Step "Copy program files -> $pkg"
if (Test-Path $pkg) { Remove-Item $pkg -Recurse -Force }
New-Item -ItemType Directory -Force $pkg | Out-Null
# The build copies FFmpeg, adb and scrcpy-server next to the exe.
$patterns = "QtScrcpy.exe", "av*.dll", "sw*.dll", "adb.exe", "Adb*.dll", "scrcpy-server", "sndcpy.apk", "sndcpy.bat"
foreach ($p in $patterns) {
    Get-ChildItem $out -Filter $p -File | Copy-Item -Destination $pkg
}
if (-not (Test-Path "$pkg\QtScrcpy.exe")) { throw "QtScrcpy.exe not found in $out" }
foreach ($need in "adb.exe", "scrcpy-server", "avcodec-58.dll") {
    if (-not (Test-Path "$pkg\$need")) { throw "$need missing in $out" }
}
Rename-Item "$pkg\QtScrcpy.exe" "pandaX.exe"
Copy-Item (Join-Path $root "config") "$pkg\config" -Recurse
Copy-Item (Join-Path $root "keymap") "$pkg\keymap" -Recurse
Copy-Item (Join-Path $root "LICENSE") "$pkg\LICENSE.txt"

Step "Qt runtime (windeployqt)"
& "$QtDir\bin\windeployqt.exe" --release --no-translations --no-compiler-runtime "$pkg\pandaX.exe" | Out-Null
if ($LASTEXITCODE) { throw "windeployqt failed" }

Step "Visual C++ runtime (app-local)"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT" -Directory | Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { throw "VC++ redist folder not found under $vs" }
Copy-Item "$($crt.FullName)\*.dll" $pkg

Step "Readme"
@"
pandaX - çoklu Android kontrol programı (QtScrcpy tabanlı)

Çalıştırma
  pandaX.exe dosyasına çift tıklayın. Kurulum gerekmez.

Telefon hazırlığı
  1. Telefonda Geliştirici seçenekleri > USB hata ayıklama'yı açın.
     (Xiaomi/Redmi/Poco: "USB hata ayıklama (güvenlik ayarları)" de açık olmalı.)
  2. Telefonu USB ile bağlayın, telefonda çıkan "USB hata ayıklamaya izin ver"
     sorusunu "Her zaman izin ver" işaretleyerek onaylayın.
  3. Telefon birkaç saniye içinde ızgarada görünür.

Çok sayıda telefon için güç beslemeli USB hub kullanın.

Ayarlar ve gruplar: %APPDATA%\QtScrcpy\QtScrcpy\config\ (pandax.ini, makrolar)

Lisans: Apache-2.0 (LICENSE.txt). QtScrcpy: https://github.com/barry-ran/QtScrcpy
"@ | Set-Content "$pkg\OKUBENI.txt" -Encoding utf8

# Which build this is (handy when the folder is copied to a test PC).
$commit = (git -C $root log -1 --format="%h %s" 2>$null)
$dirty = if (git -C $root status --porcelain 2>$null) { " (commit edilmemiş değişiklikler var)" } else { "" }
"Derleme: $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')`r`nCommit:  $commit$dirty" | Set-Content "$pkg\SURUM.txt" -Encoding utf8

if ($NoZip) {
    Write-Host "Done: $pkg" -ForegroundColor Green
    exit 0
}

Step "Zip"
$zip = Join-Path $dist ("pandaX-win64-{0}.zip" -f (Get-Date -Format "yyyyMMdd"))
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $pkg -DestinationPath $zip -CompressionLevel Optimal
$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "Done: $zip ($size MB)" -ForegroundColor Green
