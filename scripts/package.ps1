# Lays out a release in dist\Brokkr-<version>-win-x64\ and zips it.
#
#   cmake --build build --config Release
#   powershell -ExecutionPolicy Bypass -File scripts/package.ps1
#
# The folder is built fresh every time (nothing left over from earlier builds)
# and checked before zipping. The run fails when:
#   - a file is missing;
#   - a development file slipped in (.pdb, .lib, tests, the offscreen platform);
#   - an exe or DLL imports a DLL that is neither in the folder nor part of Windows.
# The Visual C++ runtime goes in app-local, so it runs on a PC that never had it.

param([string]$BuildDir)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $Root "build" }
$Bin = Join-Path $BuildDir "bin\Release"

$version = [regex]::Match((Get-Content (Join-Path $Root "CMakeLists.txt") -Raw), 'project\(Brokkr VERSION (\d+\.\d+\.\d+)').Groups[1].Value
if (-not $version) { throw "No version in CMakeLists.txt" }
$name = "Brokkr-$version-win-x64"
$dist = Join-Path $Root "dist"
$dest = Join-Path $dist $name
$missing = New-Object System.Collections.Generic.List[string]

function Copy-Required([string]$src, [string]$destDir) {
    if (Test-Path $src) { New-Item -ItemType Directory -Force $destDir | Out-Null; Copy-Item $src $destDir }
    else { $missing.Add($src) }
}

Write-Host "Packaging Brokkr $version"
if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
New-Item -ItemType Directory -Force $dest | Out-Null

# The programs, and Qt laid out fresh beside them.
Copy-Required (Join-Path $Bin "Brokkr.exe") $dest
Copy-Required (Join-Path $Bin "BrokkrWorker.exe") $dest
# The Qt the build used (its CMake cache says where).
$qtDir = [regex]::Match((Get-Content (Join-Path $BuildDir "CMakeCache.txt") -Raw), '(?m)^Qt6_DIR:PATH=(.+)$').Groups[1].Value.Trim()
if (-not $qtDir) { throw "Can't find Qt6_DIR in $BuildDir\CMakeCache.txt" }
$qtBin = [System.IO.Path]::GetFullPath((Join-Path $qtDir "..\..\..\bin"))
& (Join-Path $qtBin "windeployqt.exe") --release --no-translations --no-system-d3d-compiler --no-system-dxc-compiler `
    --no-opengl-sw --qmldir (Join-Path $Root "app\qml") (Join-Path $dest "Brokkr.exe") | Out-Null
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }
# The worker uses Qt Core and Gui only, already there for the app.

# cuBLAS (the worker imports it) from the CUDA the worker was built with.
$cuda = "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.2"
foreach ($dll in "cublas64_13.dll", "cublasLt64_13.dll") { Copy-Required (Join-Path $cuda "bin\x64\$dll") $dest }

# The Visual C++ runtime and OpenMP (ggml runs CPU work on it), app-local:
# the newest VS 2022 redistributable folder.
$redist = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\14.*\x64" -Directory |
    Sort-Object { [version]$_.Parent.Name } -Descending | Select-Object -First 1
if (-not $redist) { throw "No Visual C++ redistributable folder found" }
foreach ($dll in "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "msvcp140_codecvt_ids.dll", "vcruntime140.dll", "vcruntime140_1.dll") {
    Copy-Required (Join-Path $redist.FullName "Microsoft.VC143.CRT\$dll") $dest
}
Copy-Required (Join-Path $redist.FullName "Microsoft.VC143.OpenMP\vcomp140.dll") $dest

# Licences.
foreach ($f in "LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md", "README.md") { Copy-Required (Join-Path $Root $f) $dest }
Copy-Item (Join-Path $Root "licenses") (Join-Path $dest "licenses") -Recurse
Copy-Required (Join-Path $cuda "EULA.txt") (Join-Path $dest "licenses")
Rename-Item (Join-Path $dest "licenses\EULA.txt") "NVIDIA-CUDA-EULA.txt" -ErrorAction SilentlyContinue

# ---- Checks ----------------------------------------------------------------
$problems = New-Object System.Collections.Generic.List[string]
foreach ($m in $missing) { $problems.Add("missing: $m") }

Remove-Item (Join-Path $dest "platforms\qoffscreen.dll") -ErrorAction SilentlyContinue
$bad = Get-ChildItem $dest -Recurse -File -Include "*.pdb", "*.lib", "*.exp", "*.ilk", "test_*.exe", "qoffscreen.dll", "*.log"
foreach ($f in $bad) { $problems.Add("must not ship: $($f.FullName.Substring($dest.Length + 1))") }

function Get-PeImports([string]$path) {
    $fs = [System.IO.File]::OpenRead($path)
    try {
        $br = New-Object System.IO.BinaryReader($fs)
        $at = { param($off) [void]$fs.Seek($off, 'Begin') }
        & $at 0x3C; $pe = $br.ReadInt32()
        & $at ($pe + 6); $nsec = $br.ReadUInt16()
        & $at ($pe + 20); $optSize = $br.ReadUInt16()
        $opt = $pe + 24
        & $at $opt; $magic = $br.ReadUInt16()
        $dd = if ($magic -eq 0x20b) { $opt + 112 } else { $opt + 96 }
        & $at ($dd + 8); $impRva = $br.ReadUInt32()
        if ($impRva -eq 0) { return @() }
        $sections = for ($i = 0; $i -lt $nsec; $i++) {
            & $at ($opt + $optSize + $i * 40 + 8)
            $vsize = $br.ReadUInt32(); $va = $br.ReadUInt32(); $rsize = $br.ReadUInt32(); $raw = $br.ReadUInt32()
            [pscustomobject]@{ Va = $va; Size = [Math]::Max($vsize, $rsize); Raw = $raw }
        }
        $toOff = { param($rva) foreach ($s in $sections) { if ($rva -ge $s.Va -and $rva -lt $s.Va + $s.Size) { return $rva - $s.Va + $s.Raw } }; return -1 }
        $names = @()
        $desc = & $toOff $impRva
        while ($desc -ge 0) {
            & $at ($desc + 12); $nameRva = $br.ReadUInt32()
            if ($nameRva -eq 0) { break }
            & $at (& $toOff $nameRva)
            $sb = New-Object System.Text.StringBuilder
            while (($c = $br.ReadByte()) -ne 0) { [void]$sb.Append([char]$c) }
            $names += $sb.ToString()
            $desc += 20
        }
        return $names
    } finally { $fs.Dispose() }
}
$here = @{}
Get-ChildItem $dest -File -Filter *.dll | ForEach-Object { $here[$_.Name.ToLower()] = $true }
$system32 = Join-Path $env:WINDIR "System32"
$notWindows = '^(nvcuda|nvrtc|cudnn|cublas|cudart|qt6|msvcp|vcruntime|vcomp|concrt)'
foreach ($bin in Get-ChildItem $dest -Recurse -File -Include *.exe, *.dll) {
    try { $imports = Get-PeImports $bin.FullName }
    catch { $problems.Add("$($bin.Name) is not a readable Windows binary"); continue }
    foreach ($imp in $imports) {
        $n = $imp.ToLower()
        if ($here.ContainsKey($n) -or $n -match '^(api|ext)-ms-') { continue }
        if (($n -notmatch $notWindows) -and (Test-Path (Join-Path $system32 $imp))) { continue }
        $problems.Add("$($bin.FullName.Substring($dest.Length + 1)) imports $imp, which isn't in the package")
    }
}
if ($problems.Count -gt 0) {
    $problems | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
    throw "The package isn't usable: $($problems.Count) problems (above)."
}

# ---- Zip -------------------------------------------------------------------
$zip = Join-Path $dist "$name.zip"
Remove-Item $zip -ErrorAction SilentlyContinue
# Not Compress-Archive: in Windows PowerShell 5.1 it stores paths with
# backslashes, which unzip tools outside Windows (and some inside) get wrong.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$archive = [System.IO.Compression.ZipFile]::Open($zip, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in Get-ChildItem $dest -Recurse -File) {
        $entry = $name + "/" + $file.FullName.Substring($dest.Length + 1).Replace("\", "/")
        [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $file.FullName, $entry,
            [System.IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
} finally { $archive.Dispose() }
$hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
"$hash  $name.zip" | Set-Content (Join-Path $dist "$name.zip.sha256") -Encoding ascii
$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "Done: $zip ($size MB)"
Write-Host "SHA-256: $hash"
