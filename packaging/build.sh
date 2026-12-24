#!/usr/bin/env bash
# Called by package.sh in a disposable copy of the source tree.
set -euo pipefail
umask 022
out=$1
source /etc/os-release
case "$ID" in
    fedora) tools=(rpmbuild rpm2cpio cpio) ;;
    arch) tools=(makepkg bsdtar) ;;
    *) echo "暂不支持在 $ID 上本机打包，请指定目标发行版" >&2; exit 1 ;;
esac

for tool in xmake clang++ clang-scan-deps llvm-ar pkg-config patchelf desktop-file-validate dbus-run-session "${tools[@]}"; do
    command -v "$tool" >/dev/null || { echo "缺少打包工具 $tool" >&2; exit 1; }
done
pkg-config --print-errors --exists wayland-client

xmake f -m release --qt=/usr --test_bus=y --ccache=n
xmake -j "$JOBS" pulseclick
xmake test -j "$JOBS" --output-on-failure
version=$(xmake lua -c 'import("core.project.project"); print((project.target("pulseclick"):version()))')
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "无法确定项目版本 $version" >&2; exit 1; }

stage="$PWD/build/stage"
dest="$PWD/build/dist"
check="$PWD/build/check"
mkdir -p "$dest" "$check"
xmake install -o "$stage/usr" pulseclick
patchelf --remove-rpath "$stage/usr/bin/pulseclick"
if [[ $(patchelf --print-interpreter "$stage/usr/bin/pulseclick") == /nix/store/* ]]; then
    echo '检测到 Nix 动态链接器，请退出 nix develop 后使用发行版的编译器打包' >&2
    exit 1
fi

case "$ID" in
    fedora)
        tar -C "$stage" -cf "$PWD/build/payload.tar" usr
        rpmbuild -bb --define "_topdir $PWD/build/rpm" --define "_sourcedir $PWD/build" \
            --define "_rpmdir $dest" --define '_rpmfilename %{NAME}-%{VERSION}-%{RELEASE}.%{ARCH}.rpm' \
            --define "pulse_version $version" packaging/pulseclick.spec
        rpm2cpio "$dest"/*.rpm | (cd "$check" && cpio -idm)
        ;;
    arch)
        mkdir build/arch
        tar -C "$stage" -cf "$PWD/build/arch/payload.tar" usr
        hash=$(sha256sum build/arch/payload.tar)
        sed -e "s/@VERSION@/$version/" -e "s/@SHA256@/${hash%% *}/" \
            packaging/PKGBUILD.in > build/arch/PKGBUILD
        (cd build/arch && PKGDEST="$dest" PKGEXT=.pkg.tar.zst makepkg --clean)
        bsdtar -xf "$dest"/*.pkg.tar.zst -C "$check"
        ;;
esac

# Test the archive after the distro's own strip and packaging steps.
appid=io.github.pulseclick.PulseClick
desktop-file-validate "$check/usr/share/applications/$appid.desktop"
cmp qml/icons/brand.svg "$check/usr/share/icons/hicolor/scalable/apps/$appid.svg"
cmp LICENSE "$check/usr/share/licenses/pulseclick/LICENSE"
"$check/usr/bin/pulseclick" --license | cmp LICENSE -
"$check/usr/bin/pulseclick" --help | grep -Fx "PulseClick $version"
cp -v "$dest"/pulseclick* "$out/"
