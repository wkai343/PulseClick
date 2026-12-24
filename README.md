# PulseClick 1.4.0

适用于 Linux Wayland 的中文鼠标连点器。左右键可独立启停，也可同时运行，分别使用固定连点或点击倍增。

[使用指南](docs/usage.md) · [主界面截图](docs/screenshots/dual-live.png) · [Mini 悬浮窗截图](docs/screenshots/mini-dual.png)

## 安装与运行

构建需要 Xmake 3.1.3+、支持 C++23 模块的 Clang、`clang-scan-deps`、`llvm-ar`、Linux 输入设备头文件和 Qt 6.4+ 开发包（Qt Base、Qt Declarative）。运行时还需 Qt Wayland 和 Qt SVG。

```bash
xmake
xmake run pulseclick            # 直接运行
xmake run pulseclick --install  # 安装或更新到当前用户
xmake test --output-on-failure  # 运行测试，需 Qt Test
```

安装后可从应用菜单打开 **PulseClick** 或 **Mini**。在右上角的问号菜单中选择 **卸载**，或运行 `~/.local/bin/pulseclick --uninstall`。卸载会清除全局快捷键，保留预设。

使用 Nix 时，启用 `nix-command` 和 `flakes` 后，在项目根目录用 `nix run .` 运行或用 `nix profile add .` 安装。开发和测试可用 `nix develop` 和 `nix flake check`。

## 设备与权限

PulseClick 需要读取实体鼠标的 `/dev/input/eventN`，并写入 `/dev/uinput` 或 `/dev/input/uinput`。可在问号菜单中检测，或运行 `pulseclick --check`。检测时不会发送点击。

若权限不足，请让管理员仅为当前用户授权所需设备。不要以 root 身份运行程序或向所有用户开放输入设备。

## 快速上手

1. 在 **编辑按键** 中选择左键或右键，设置模式和参数。
2. 点击 **启动左键** 或 **启动右键**，将指针移出窗口后开始连点。要同时启动，先点选两键再移出。
3. 点击 **全部停止** 或在窗口聚焦时按 **Esc**，可停止两键并取消待启动任务。

**指针移入 Mini 会暂停连点，移出后恢复。移回主窗口不会暂停，操作前请先停止连点。**

## 许可证

PulseClick 采用 [MIT 许可证](LICENSE)。运行 `pulseclick --license` 可查看许可全文。第三方依赖遵循各自的许可证。
