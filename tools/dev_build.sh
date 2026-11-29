#!/usr/bin/env bash
# Incremental build for neXt-Ray work.
#
#   tools/dev_build.sh            DX12 exe only, no link-time code generation — after a one-file change: ~15 s
#   tools/dev_build.sh -a         both exes (DX11 and DX12)
#   tools/dev_build.sh -r         the real release build (WPO/LTCG), DX12 exe only — after a changed file: ~80 s
#   tools/dev_build.sh -a -r      both exes, release build
#   tools/dev_build.sh -g         release build for playing: every profiler scope compiled out, and the exe is
#                                 copied to <game>/bin/AnomalyDX12AVX_release.exe
#
# Why: in the release configurations every exe link runs LTCG over ~30 static libraries, which is ~75 s of the
# ~80 s an incremental build takes (and ~2 x 75 s when the solution builds both exes). The fast build turns /GL and
# LTCG off (tools/dev_fast.props) and keeps its objects in _build/intermediate/<config>/<project>/fast/, so the
# release build's objects stay valid. Use -r for numbers you want to compare or ship.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"
solution="$root/src/engine-vs2022.sln"

target=(-t:xrEngineDX12)
fast=1
gaming=0
for arg in "$@"; do
	case "$arg" in
		-a|--all) target=() ;;
		-r|--release) fast=0 ;;
		-g|--gaming) fast=0; gaming=1 ;;
		-h|--help) sed -n '2,16p' "${BASH_SOURCE[0]}"; exit 0 ;;
		*) echo "unknown option: $arg" >&2; exit 2 ;;
	esac
done

vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
vs="$("$vswhere" -latest -property installationPath | tr -d '\r')"
if [ -z "$vs" ]; then echo "Visual Studio not found (vswhere returned nothing)" >&2; exit 1; fi
command -v cygpath >/dev/null && vs="$(cygpath -u "$vs")"
msbuild="$vs/MSBuild/Current/Bin/MSBuild.exe"
if [ ! -x "$msbuild" ]; then echo "MSBuild not found at $msbuild" >&2; exit 1; fi

args=(-nologo -m -v:m -p:Configuration=DX11-AVX)
props=""
if [ "$fast" = 1 ]; then
	props="$here/dev_fast.props"
elif [ "$gaming" = 1 ]; then
	props="$here/dev_gaming.props"
fi
if [ -n "$props" ]; then
	command -v cygpath >/dev/null && props="$(cygpath -w "$props")"
	args+=("-p:ForceImportBeforeCppTargets=$props")
fi

cd "$root/src"
time "$msbuild" "${args[@]}" "${target[@]}" "$solution"

if [ "$gaming" = 1 ]; then
	exe="$root/_build/_game/bin_dbg/AnomalyDX12AVX.exe"
	install_dir="${NEXTRAY_INSTALL_DIR:-/c/Games/Stalker_Anomaly/bin}"
	cp "$exe" "$install_dir/AnomalyDX12AVX_release.exe"
	ls -l "$exe" "$install_dir/AnomalyDX12AVX_release.exe"
fi
