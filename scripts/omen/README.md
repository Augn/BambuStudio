# Omen Windows 便携版

Omen 1.0.1 基于 Bambu Studio `v02.09.02.65`，默认使用简体中文。安装目录里的 `configuration` 文件夹用于保存本版配置。请保留原程序名 `bambu-studio.exe`，以便上游组件正确识别。配置向导完成后，首页可浏览和搜索 MakerWorld。登录及下载模型需要拓竹网络插件，插件不随包分发。

## 局域网发送

桌面端在准备和提交时检查选中的设备、连接、状态时效及打印进度。只有明确空闲或上一任务已经完成时才能进入局域网发送。双端接入经过 P2S 与 P3C 仿真，仍需在具体机型、固件和网络插件上验证。

默认独立运行。需要与网页协调时，由管理员在本机为程序进程配置 `OMEN_BRIDGE_PORT` 和 `OMEN_BRIDGE_TOKEN`。端口必须指向经授权转发到同一台打印机配套桥接服务的本机回环端口。密钥使用独立随机生成的 64 位小写十六进制字符串，不要使用打印机访问码或网页密钥。缺少任一项、无法联系打印桥、设备不匹配或桥接拒绝时会中止发送。配置不随安装包分发。

协调接口仅用于 Windows 的本地打印提交路径。通过本机回环向 `/omen/desktop` 发送 POST，正文为动作、Unix 秒时间戳、32 位随机十六进制请求标识、签名，以单个空格分隔。动作是 `claim` 或 `finish`。签名是以密钥的 ASCII 字节为键，对设备序列号、换行符和前三项正文计算的 HMAC-SHA256 小写十六进制字符串。成功响应为 HTTP 200，`X-Omen-Ack` 使用相同算法，前三项正文前多加 `ok `。桥接应在等待状态前占位，在确认设备空闲后才释放。云端、其他软件和未配置的客户端不受此锁约束。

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
gh release create omen-v1.0.1 --repo Augn/BambuStudio --target '<已推送提交>' --title 'Omen Bambu Studio 1.0.1' --notes 'Windows x64 便携版。新增 Omen 标识、简体中文默认界面和独立更新渠道。解压到新的可写目录，保留 configuration 文件夹后运行 bambu-studio.exe。源码 https://github.com/Augn/BambuStudio/tree/omen-v1.0.1' ../artifacts/Omen-BambuStudio-1.0.1-win-x64.zip ../artifacts/Omen-BambuStudio-1.0.1-win-x64.zip.sha256
```
