#Requires -Version 7.2
using namespace System.IO
using namespace System.IO.Compression
using namespace System.Security.Cryptography

[CmdletBinding()]
param(
    [string]$InstallDir = "$PSScriptRoot/../../../Omen",
    [string]$ManifestPath = "$PSScriptRoot/../../../build/install_manifest.txt",
    [string]$OutputDir = "$PSScriptRoot/../../../artifacts",
    [switch]$CheckOnly
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw '请在 Windows 上运行此工具。' }

$repo = [Path]::GetFullPath("$PSScriptRoot/../..")
$install = [Path]::TrimEndingDirectorySeparator((Get-Item -LiteralPath $InstallDir).FullName)
$manifest = (Get-Item -LiteralPath $ManifestPath).FullName
$output = [Path]::GetFullPath($OutputDir, $PWD.ProviderPath)
$header = [File]::ReadAllText("$repo/src/slic3r/GUI/OmenRelease.hpp")
$versions = [regex]::Matches($header, '(?m)^\s*inline\s+constexpr\s+char\s+version\[\]\s*=\s*"((?:0|[1-9]\d*)(?:\.(?:0|[1-9]\d*)){2})"\s*;')
if ($versions.Count -ne 1) { throw 'OmenRelease.hpp 中应有唯一的三段式 Omen 版本号。' }
$version = $versions[0].Groups[1].Value
$name = "Omen-BambuStudio-$version-win-x64.zip"
$zipPath = Join-Path $output $name
$checksumPath = "$zipPath.sha256"

# 仅接受 Windows x64 安装目标声明的这些二进制文件。新增运行库时应先审查清单。
$binaries = @'
bambu-studio.exe BambuStudio.dll libgmp-10.dll libmpfr-4.dll WebView2Loader.dll
TKBO.dll TKBRep.dll TKCAF.dll TKCDF.dll TKernel.dll TKG2d.dll TKG3d.dll
TKGeomAlgo.dll TKGeomBase.dll TKHLR.dll TKLCAF.dll TKMath.dll TKMesh.dll
TKPrim.dll TKService.dll TKShHealing.dll TKSTEP.dll TKSTEP209.dll TKSTEPAttr.dll
TKSTEPBase.dll TKTopAlgo.dll TKV3d.dll TKVCAF.dll TKXCAF.dll TKXDESTEP.dll TKXSBase.dll
freetype.dll avcodec-61.dll swresample-5.dll swscale-8.dll avutil-59.dll
'@ -split '\s+'
$required = $binaries + @(
    'resources/images/omen-print-logo.png',
    'resources/i18n/zh_CN/BambuStudio.mo',
    'resources/web/device_page/dist/index.html'
)
$blocked = '(?i)(^|/)(?:\.|(?:configuration|plugins?|users?|logs?|cache|ota|accounts?|tokens?|cookies?|secrets?|credentials|private)(?:/|$))|(?:^|/)package(?:-lock)?\.json$'
$resource = '^resources/(?:calib|cert|dailytip|data|filament_mixing|flush|fonts|hms|i18n|images|info|model|printers|profiles|profiles_template|shaders|tooltip|web)/.+(?:\.(?:3mf|cer|css|fs|gcode|gif|html|icns|ico|ini|jpg|js|json|less|md|mo|otf|png|scss|step|stl|svelte|svg|ts|ttf|txt|vs)|/LICENSE)$'
$privateText = [regex]::new('(?i)[a-z]:[\\/]+Users[\\/]+|-----BEGIN [A-Z ]*PRIVATE KEY-----|github_pat_[a-z0-9_]{30,}|gh[opsru]_[a-z0-9]{30,}|(?:api[_-]?key|access[_-]?token|refresh[_-]?token|password|secret)["'']?\s*[:=]\s*["''][a-z0-9._=+/~-]{16,}')

function Get-StreamDigest([Stream]$Stream) {
    try { return [Convert]::ToHexString([SHA256]::HashData($Stream)) }
    finally { $Stream.Dispose() }
}

function Assert-PlainPath([string]$FilePath) {
    if ([File]::GetAttributes($FilePath) -band [FileAttributes]::ReparsePoint) {
        throw '清单或输入包含链接或目录联接，已停止。'
    }
}

# 禁止依据安装目录的当前内容递归打包。即使运行过程序，也不收集任何配置。
$files = @{}
$folders = @{}
Assert-PlainPath $install
Assert-PlainPath $manifest
foreach ($line in [File]::ReadLines($manifest)) {
    if ([string]::IsNullOrWhiteSpace($line)) { continue }
    if ($line -notmatch '^[A-Za-z]:[\\/]' -or $line.Substring(2) -match '[:*?<>|"]|[. ](?:[\\/]|$)') {
        throw '安装清单包含非法路径。'
    }
    $path = [Path]::GetFullPath($line)
    if (-not $path.StartsWith("$install\", [StringComparison]::OrdinalIgnoreCase)) {
        throw '清单目标与 InstallDir 不一致。请用同一目录重新执行 cmake --install。'
    }
    $rel = $path.Substring($install.Length + 1).Replace('\', '/')
    if ($rel.StartsWith('resources/')) {
        if ($rel -match $blocked -or $rel -in @('resources/web/guide/22/test.js', 'resources/web/homepage3/js/test.js')) { continue }
        if ($rel -notmatch $resource -and $rel -notin @('resources/Icon.icns', 'resources/check_access_code.txt')) { continue }
    } elseif ($rel -notin $binaries) { continue }
    if ($files.ContainsKey($rel)) { throw '安装清单包含重复条目。' }
    $dir = [Path]::GetDirectoryName($path)
    while ($dir -ne $install -and -not $folders.ContainsKey($dir)) {
        Assert-PlainPath $dir
        $folders[$dir] = $true
        $dir = [Path]::GetDirectoryName($dir)
    }
    Assert-PlainPath $path
    if (-not [File]::Exists($path)) { throw "缺少安装文件 $rel" }
    $files[$rel] = $path
}
foreach ($rel in $required) {
    if (-not $files.ContainsKey($rel)) { throw "Omen 安装清单缺少 $rel" }
}
if ([Diagnostics.FileVersionInfo]::GetVersionInfo($files['bambu-studio.exe']).ProductName -ne 'Omen Bambu Studio') {
    throw '可执行文件不是 Omen 版本，已停止。'
}

# 资源必须与本次源码树（含构建生成的设备页）逐字节一致。对程序文件只验证，不改写。
$hashes = @{}
foreach ($rel in $files.Keys) {
    $path = $files[$rel]
    $hashes[$rel] = Get-StreamDigest ([File]::OpenRead($path))
    if ($rel.StartsWith('resources/')) {
        $source = Join-Path $repo $rel
        if ($hashes[$rel] -ne (Get-StreamDigest ([File]::OpenRead($source)))) { throw "资源与源码树不一致：$rel" }
        if ($rel -match '\.(?:html|js|json|ini|txt|css|md|svg|ts|svelte)$' -and $privateText.IsMatch([File]::ReadAllText($path))) {
            throw "资源中发现疑似本机路径或凭据，请检查 $rel"
        }
    } else {
        $reader = [BinaryReader]::new([File]::OpenRead($path))
        try {
            if ($reader.ReadUInt16() -ne 0x5a4d) { throw "无效的程序文件 $rel" }
            $reader.BaseStream.Position = 0x3c
            $reader.BaseStream.Position = $reader.ReadUInt32()
            if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) { throw "非 x64 程序文件 $rel" }
        } finally { $reader.Dispose() }
    }
}
Assert-PlainPath "$repo/LICENSE"
$files['LICENSE'] = "$repo/LICENSE"
$hashes['LICENSE'] = Get-StreamDigest ([File]::OpenRead($files['LICENSE']))
$notice = @"
Omen Bambu Studio $version · Windows x64 便携版
本版本由 Omen 基于 Bambu Studio 修改，并非拓竹官方发行版。
修改内容包括 Omen 标识、简体中文默认界面和 Omen 软件更新渠道。
局域网发送前会检查设备和状态。网页与桌面同时发送时的互斥需要另行配置配套打印桥，默认不启用。
双端接入已进行模拟测试，真机兼容性有待验证。请勿在两端同时发送同一任务。
原作者及贡献者保留各自版权。授权条款见随附的 GNU AGPL v3 许可证 LICENSE。
本地源码包 Omen-BambuStudio-$version-source.zip
公开发布后的源码标签 https://github.com/Augn/BambuStudio/tree/omen-v$version
上游源码 https://github.com/bambulab/BambuStudio

请解压到可写的新目录，保留空 configuration 文件夹，运行 bambu-studio.exe。
初次运行请完成配置向导，选择所在地区、打印机和耗材。可从「帮助 → 配置向导」重新进入。
在首页的「在线模型」中可浏览和搜索 MakerWorld。登录及「下载并打开」需要另行安装拓竹网络插件。
本包不包含个人配置和网络插件。更新时请先保存项目，关闭程序，把原 configuration 文件夹复制到解压后的新目录。
从「帮助 → 检查新版本」检查 Omen 发布包。确认后在浏览器下载，程序不会自动覆盖现有版本。
"@
$notes = [Text.Encoding]::UTF8.GetBytes($notice)
$hashes['OMEN-NOTICE.txt'] = [Convert]::ToHexString([SHA256]::HashData($notes))
$hashes['configuration/'] = [Convert]::ToHexString([SHA256]::HashData([byte[]]::new(0)))
if ($CheckOnly) {
    Write-Output "预检通过 $name，预计 $($hashes.Count) 个归档条目。未生成文件。"
    return
}

if ($zipPath.StartsWith("$install\", [StringComparison]::OrdinalIgnoreCase)) { throw '输出目录不能位于安装目录内。' }
if ((Test-Path -LiteralPath $zipPath) -or (Test-Path -LiteralPath $checksumPath)) { throw '目标文件已存在，请另选输出目录。' }
[void][Directory]::CreateDirectory($output)
$tmp = Join-Path $output ([Path]::GetRandomFileName())
try {
    $zip = [ZipFile]::Open($tmp, [ZipArchiveMode]::Create)
    try {
        foreach ($rel in ($files.Keys | Sort-Object -CaseSensitive)) {
            [void][ZipFileExtensions]::CreateEntryFromFile($zip, $files[$rel], $rel, [CompressionLevel]::Optimal)
        }
        $stream = $zip.CreateEntry('OMEN-NOTICE.txt').Open()
        try { $stream.Write($notes, 0, $notes.Length) } finally { $stream.Dispose() }
        [void]$zip.CreateEntry('configuration/')
    } finally { $zip.Dispose() }

    # 重读每个条目并核对 SHA256，确保文件集合、配置目录和内容均与预检一致。
    $zip = [ZipFile]::OpenRead($tmp)
    try {
        foreach ($entry in $zip.Entries) {
            $rel = $entry.FullName
            if (-not $hashes.ContainsKey($rel) -or $hashes[$rel] -ne (Get-StreamDigest ($entry.Open()))) {
                throw '归档包含多余、重复或校验失败的条目。'
            }
            $hashes.Remove($rel)
        }
        if ($hashes.Count) { throw '归档有遗漏。' }
    } finally { $zip.Dispose() }
    $digest = (Get-StreamDigest ([File]::OpenRead($tmp))).ToLowerInvariant()
    [File]::Move($tmp, $zipPath)
    [File]::WriteAllText($checksumPath, "$digest  $name" + [Environment]::NewLine, [Text.Encoding]::ASCII)
    Write-Output "$digest  $name"
} finally {
    if ([File]::Exists($tmp)) { Remove-Item -LiteralPath $tmp }
}
