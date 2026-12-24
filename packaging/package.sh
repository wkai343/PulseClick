#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo '用法: ./packaging/package.sh {fedora|arch|all|local}'
    echo 'local 使用本机工具链，其他目标使用 Podman 或 Docker。'
    echo "输出目录为当前目录下的 build/packages/。"
}

case ${1:-} in
    fedora|arch|all|local) [[ $# == 1 ]] || { usage >&2; exit 2; } ;;
    --help|-h) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
esac

jobs=${JOBS:-4}
[[ $jobs =~ ^[1-9][0-9]*$ ]] || { echo 'JOBS 必须是正整数' >&2; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
out="$PWD/build/packages"
work=$(mktemp -d)
trap 'rm -r -- "$work"' EXIT

# A clean source tree also limits what gets sent to the container engine.
mkdir "$work/src"
cp -R "$root"/{LICENSE,xmake.lua,xmake,src,qml,tests,packaging} "$work/src/"
# Nix flake sources are read-only, including the directories.
chmod -R u+w "$work/src"
cd "$work/src"
mkdir -p "$out"

if [[ $1 == local ]]; then
    JOBS=$jobs ./packaging/build.sh "$out"
    exit
fi

engine=${CONTAINER_ENGINE:-}
if [[ -z $engine ]]; then
    if command -v podman >/dev/null; then engine=podman; else engine=docker; fi
fi
command -v "$engine" >/dev/null || { echo "请安装 Podman 或 Docker" >&2; exit 1; }

targets=("$1")
if [[ $1 == all ]]; then targets=(fedora arch); fi
for target in "${targets[@]}"; do
    case "$target" in
        fedora) image=registry.fedoraproject.org/fedora:45 ;;
        arch)   image=docker.io/library/archlinux:latest ;;
    esac
    "$engine" build --build-arg "BASE=$image" --build-arg "JOBS=$jobs" \
        --output "type=local,dest=$work/$target" -f packaging/Containerfile .
    cp -v "$work/$target"/pulseclick* "$out/"
done
