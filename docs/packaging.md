# 构建发行版安装包

在项目根目录执行打包命令。安装包保存在 `build/packages/`，版本取自 `xmake.lua`。安装后使用系统的 Qt 和 Wayland 库，无需 Nix 或容器。

| 目标 | 构建命令 | 格式 | 安装命令 |
| --- | --- | --- | --- |
| Fedora 45 | `./packaging/package.sh fedora` | `.rpm` | `sudo dnf install ./文件名.rpm` |
| Arch Linux | `./packaging/package.sh arch` | `.pkg.tar.zst` | `sudo pacman -U ./文件名.pkg.tar.zst` |

安装时选用与系统和处理器架构匹配的包，在包所在目录将文件名换成实际名称。

## 使用容器打包

准备好 Podman 或支持 BuildKit 的 Docker，然后执行以下任一命令。

```bash
./packaging/package.sh all
nix run .#package -- all
```

两条命令都会依次构建 Fedora 和 Arch Linux 安装包。将 `all` 换成 `fedora` 或 `arch` 可单独构建。默认优先使用 Podman，可用 `CONTAINER_ENGINE=docker` 指定 Docker，用 `JOBS=8` 调整并行编译任务数。

## 在本机打包

若当前系统就是目标发行版，可以直接使用本机工具链，全程无需容器。请用普通用户运行。

```bash
./packaging/package.sh local
# 或由 Nix 提供 Xmake、patchelf 和 desktop-file-validate
nix run .#package -- local
```

本机需要[构建与测试依赖](../README.md#xmake)、`pkg-config`、Wayland 开发包和对应的打包工具。Fedora 使用 `rpm-build` 和 `cpio`，Arch Linux 使用 `base-devel`。依赖清单见 [Containerfile](../packaging/Containerfile)。

脚本在临时目录中构建，运行完整测试后打包，再解包校验程序版本、许可证、菜单项和图标。生成的包未签名。安装包不会更改输入设备权限，首次使用前可运行 `pulseclick --check` [检查设备](../README.md#设备与权限)。

## 发布到 GitHub Releases

先确认要发布的提交包含[发布工作流](../.github/workflows/release.yml)，并且 `xmake.lua` 中的版本号正确。在该提交上创建并推送标签，将下面的 `X.Y.Z` 换成实际版本号。

```bash
git tag vX.Y.Z
git push origin refs/tags/vX.Y.Z
```

推送 `vX.Y.Z` 标签后，GitHub Actions 会核对版本号，并行构建和测试 Fedora 与 Arch Linux 的 x86_64 安装包。两个包都通过检查后，工作流会创建 Release，自动生成发布说明，附上两个安装包和 `SHA256SUMS`。版本不符、测试失败或缺少任一安装包时，工作流会停止发布。

下载三个文件后，在同一目录运行 `sha256sum -c SHA256SUMS` 可校验安装包。
