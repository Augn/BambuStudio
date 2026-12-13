# Omen Windows 便携版

Omen 1.0.0 基于 Bambu Studio `v02.09.02.65`，默认使用简体中文。安装目录里的 `configuration` 文件夹用于保存本版配置。请保留原程序名 `bambu-studio.exe`，以便上游组件正确识别。配置向导完成后，首页可浏览和搜索 MakerWorld。登录及下载模型需要拓竹网络插件，插件不随包分发。

## 构建 Windows x64

在 Visual Studio 2022 的 x64 开发人员 PowerShell 中，从源码根目录运行以下命令。使用 CMake 3.31、Git、Perl、pkg-config、Node.js 22、pnpm 10 和 Windows SDK。按本机安装情况调整 SDK 版本号。构建产物和依赖放在源码目录外。

```powershell
$base = (Resolve-Path ..).Path.Replace('\','/')
$sdk = 'C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0'
$prefix = "$base/libs/usr/local"
cmake -S deps -B ../depbuild -G "Visual Studio 17 2022" -A x64 "-DDESTDIR=$base/libs" "-DDEP_DOWNLOAD_DIR=$base/downloads" -DCMAKE_BUILD_TYPE=Release -DDEP_DEBUG=OFF
cmake --build ../depbuild --config Release --parallel 5

# 依赖包中的 FFmpeg .pc 文件使用相对路径。单独生成副本供 pkg-config 读取。
$pc = "$base/ffmpeg-pc"
New-Item -ItemType Directory -Force -Path $pc | Out-Null
foreach ($lib in 'avcodec','swscale','avutil') {
    $filename = "lib$lib.pc"
    $data = [IO.File]::ReadAllText("$prefix/lib/pkgconfig/$filename")
    [IO.File]::WriteAllText("$pc/$filename", $data.Replace('./dist', $prefix))
}
$env:PKG_CONFIG_PATH = $pc
cmake -S . -B ../build -G "Visual Studio 17 2022" -A x64 -DBBL_RELEASE_TO_PUBLIC=1 -DBBL_INTERNAL_TESTING=0 "-DCMAKE_PREFIX_PATH=$prefix" "-DCMAKE_INSTALL_PREFIX=$base/Omen" -DCMAKE_BUILD_TYPE=Release "-DWIN10SDK_PATH=$sdk"
cmake --build ../build --config Release --target install --parallel 3
New-Item -ItemType Directory -Force -Path ../Omen/configuration | Out-Null
```

## 打包

在 Windows x64 的 PowerShell 7.2 或更高版本中，从源码根目录执行。使用同一次 Release 构建的安装目录和 `install_manifest.txt`。默认使用源码目录同级的 `Omen`、`build` 和 `artifacts`。

```powershell
./scripts/omen/Package-Windows.ps1 -CheckOnly
./scripts/omen/Package-Windows.ps1 -InstallDir ../Omen -ManifestPath ../build/install_manifest.txt -OutputDir ../artifacts
```

升级时先递增 `src/slic3r/GUI/OmenRelease.hpp` 的版本号，然后重新编译、安装和打包。预检验证 x64 二进制文件、Omen 标识和安装资源。打包后逐项核对 SHA256，并生成同名 `.zip.sha256`。已有产物不会被覆盖。

启动时和「帮助 → 检查新版本」都会检查本仓库的 GitHub Releases。版本标签格式为 `omen-v主版本.次版本.修订号`，默认仅接收正式版本。选择「跳过此版本」仅影响启动检查。确认下载后，在浏览器中获取 ZIP，核对 SHA256，关闭程序，解压到新目录并复制旧的 `configuration` 文件夹。打印机预设、网络插件及云服务版本要求仍沿用上游机制。

ZIP 包含程序、运行库、资源、空的 `configuration/`、上游许可证和修改说明。排除本地配置、插件、日志、调试符号和源码映射。二进制文件按原样保留，编译器内嵌的源码路径或 PDB 路径可能仍存在。发布前请在新目录解压试运行，核对中文界面、版本、更新提示和模型导入。

## 手动发布示例

工具只在本地生成文件。确认对应源码已推到 `Augn/BambuStudio`，将占位符换成该版本源码的完整提交 SHA。下面的命令会创建公开发布，版本标签和 ZIP 名称必须与客户端约定完全一致。

```powershell
gh release create omen-v1.0.0 --repo Augn/BambuStudio --target '<已推送提交>' --title 'Omen Bambu Studio 1.0.0' --notes 'Windows x64 便携版。新增 Omen 标识、简体中文默认界面和独立更新渠道。解压到新的可写目录，保留 configuration 文件夹后运行 bambu-studio.exe。源码 https://github.com/Augn/BambuStudio/tree/omen-v1.0.0' ../artifacts/Omen-BambuStudio-1.0.0-win-x64.zip ../artifacts/Omen-BambuStudio-1.0.0-win-x64.zip.sha256
```
