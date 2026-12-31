#!/bin/sh
# Installs the Qt port of Notepad++ with the Alexandrite style, for the current user. See --help.
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu

# The Qt port with fixes that it does not have yet, in the state that this version of Alexandrite was tested with
npp_url=https://github.com/onehalf/notepad-plus-plus.git
npp_commit=b8053e83fad5d1cb30b9980629c7de9fb02a42af

here=$(dirname "$(readlink -f "$0")")
prefix=${PREFIX:-$HOME/.local}
work=${XDG_CACHE_HOME:-$HOME/.cache}/alexandrite
mode=full
program=

usage() {
	cat <<END
Usage: ./install.sh [option]

  (no option)            Build Notepad++ and Alexandrite and install both side by side
  --style-only [PROGRAM] Use a Notepad++ (Qt port) that is already installed.
                         Everything works except the tools beside the theme list.
  --uninstall            Remove what this script installed. Your settings stay.

Installs into $prefix (change it with PREFIX=...). Never needs root for that.
END
}

case ${1:-} in
	'') ;;
	--style-only) mode=style; program=${2:-$(command -v notepad++ || true)} ;;
	--uninstall) mode=uninstall ;;
	-h|--help) usage; exit 0 ;;
	*) usage >&2; exit 2 ;;
esac

lib=$prefix/lib/alexandrite
launcher=$prefix/bin/npp-alexandrite
desktop=$prefix/share/applications/npp-alexandrite.desktop

if [ $mode = uninstall ]; then
	rm -rf "$lib" "$work"
	rm -f "$launcher" "$desktop"
	echo "Removed. Your Notepad++ settings are still in ${XDG_CONFIG_HOME:-$HOME/.config}/notepad++"
	exit 0
fi

missing=
for tool in git cmake c++ readelf; do
	command -v $tool >/dev/null || missing="$missing $tool"
done
if [ -n "$missing" ]; then
	echo "Missing:$missing" >&2
	echo "The README lists the packages to install for each distribution." >&2
	exit 1
fi
if [ $mode = style ] && [ ! -x "$program" ]; then
	echo "No Notepad++ found. Give its path: ./install.sh --style-only /path/to/notepad++" >&2
	exit 1
fi

jobs=$(nproc 2>/dev/null || echo 2)
mkdir -p "$work"

if [ $mode = full ]; then
	src=$work/npp-src
	echo "==> Getting the Qt port of Notepad++ ($npp_commit)"
	[ -d "$src/.git" ] || git clone --filter=blob:none --no-checkout "$npp_url" "$src"
	git -C "$src" remote set-url origin "$npp_url" # version 0.1.0 used another one
	git -C "$src" cat-file -e "$npp_commit^{commit}" 2>/dev/null || git -C "$src" fetch origin
	git -C "$src" -c advice.detachedHead=false checkout --quiet "$npp_commit"

	echo "==> Building Notepad++ (this is the long part)"
	cmake -S "$src" -B "$work/npp-build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$lib/npp" \
		-DNPP_BUILD_TESTS=OFF -DNPP_BUILD_PLUGINS=OFF -DNPP_INSTALL_DESKTOP_INTEGRATION=OFF
	cmake --build "$work/npp-build" -j "$jobs"
	# Again: after an update, a changed .ui file is only compiled in by the next pass
	cmake --build "$work/npp-build" -j "$jobs"
	program=$lib/npp/bin/notepad++
else
	src=$work/none
fi

echo "==> Building Alexandrite"
rm -rf "$work/build"
cmake -S "$here" -B "$work/build" -DNPP_SOURCE_DIR="$src" -DNPP_BUILD_DIR="$work/npp-build" -DALEXANDRITE_TESTS=OFF
cmake --build "$work/build" -j "$jobs"

echo "==> Installing into $prefix"
rm -rf "$lib"
[ $mode = style ] || cmake --install "$work/npp-build" >/dev/null
mkdir -p "$lib" "$prefix/bin" "$prefix/share/applications"
cp -r "$work/build/plugins" "$lib/plugins"

icon=notepad-plus-plus
if [ $mode = full ]; then
	icon=$lib/icon.png
	cp "$src/PowerEditor/installer/linux/icons/hicolor/256x256/apps/notepad-plus-plus.png" "$icon"
fi

cat >"$launcher" <<END
#!/bin/sh
# Notepad++ with the Alexandrite style. Written by install.sh, which overwrites it: settings belong in alexandrite.ini.
# A desktop's own Qt theme can force its colours on menus and tabs, so the generic one is used unless you say otherwise.
# ALEXANDRITE_OFF=1 starts the same Notepad++ without the style, to see whose fault a problem is.
export QT_QPA_PLATFORMTHEME="\${ALEXANDRITE_PLATFORMTHEME-generic}" QT_STYLE_OVERRIDE=alexandrite
[ -z "\${ALEXANDRITE_OFF:-}" ] || QT_STYLE_OVERRIDE=fusion
export QT_PLUGIN_PATH="$lib/plugins\${QT_PLUGIN_PATH:+:\$QT_PLUGIN_PATH}"
exec "$program" "\$@"
END
chmod +x "$launcher"

cat >"$desktop" <<END
[Desktop Entry]
Type=Application
Name=Notepad++ (Alexandrite)
GenericName=Text Editor
Comment=Notepad++ for Linux with the Alexandrite style
Exec="$launcher" %F
Icon=$icon
Terminal=false
StartupNotify=true
StartupWMClass=Notepad++
Categories=Qt;Utility;TextEditor;
MimeType=text/plain;
END

echo
echo "Done. Start it from your applications menu, or with: $launcher"
case :$PATH: in *":$prefix/bin:"*) ;; *) echo "($prefix/bin is not in your PATH, so the short name npp-alexandrite will not work yet.)" ;; esac
