#!/bin/sh
# Toolbelt: the emulator tests (README.md, Tests; docs/testing.md).
#
# Runs the built firmware in rp2040js (github.com/wokwi/rp2040js) with a
# Winbond-like flash model (tb-emu.ts), for each board and each flash size
# the board lists in boards/NAME.cmake: the installer, Toolbelt's boot2 and
# early entry, the menu over USB serial, the status LED, starting apps,
# resets, the BOOTSEL button, the full-screen menu. RP2040 boards only:
# rp2040js has no RP2350 (those boards are host-tested: ../tb_test.c).
#
# Needs: node 18 or later, git, a C compiler (for ../mkimage), and each
# board built in build/NAME (cmake -B build/NAME -DTB_BOARD=NAME).
#
#   test/emu/run.sh                 every board in boards/ that is built
#   test/emu/run.sh pico            one board
# RP2040JS=dir: an rp2040js checkout to use. BASIC_UF2=...: Machdyne BASIC
# as an app on the Werkzeug (below).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
TB=$(cd "$HERE/../.." && pwd)
APPS_DIR="$TB/test/apps"
RP=${RP2040JS:-$HERE/rp2040js}
RP_COMMIT=a4068f7b65aafd313a9bf41c1256252f7a0df0c6     # rp2040js 1.4.3

BOARDS=$*
[ -n "$BOARDS" ] || BOARDS=$(cd "$TB/boards" && ls *.cmake | sed 's/\.cmake$//')

if [ ! -d "$RP" ]; then
	git clone -q https://github.com/wokwi/rp2040js "$RP"
	git -C "$RP" checkout -q $RP_COMMIT
fi
[ -d "$RP/node_modules" ] || (cd "$RP" && npm install --silent)
cp "$HERE"/tb-*.ts "$RP/demo/"
make -s -C "$TB/test" mkimage

# a setting from a board file: set(NAME value ...)
setting() { sed -n "s/^[[:space:]]*set([[:space:]]*$2[[:space:]]\{1,\}\([^)]*\))/\1/p" "$TB/boards/$1.cmake" | tr -d '"' | head -1; }

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
APPS="apps/dirtyJtag.uf2=$APPS_DIR/dirtyJtag.uf2 apps/musli.uf2=$APPS_DIR/musli.uf2"
cd "$RP"
fail=0
ran=0
skipped=0
for BOARD in $BOARDS; do
	BUILD=${TB_BUILD_ROOT:-$TB/build}/$BOARD
	if [ ! -f "$BUILD/toolbelt-$BOARD.uf2" ]; then
		[ -n "$*" ] && { echo "$BOARD: not built (cmake -B build/$BOARD -DTB_BOARD=$BOARD)"; exit 1; }
		echo "($BOARD: not built, skipped)"
		continue
	fi
	case "$(setting $BOARD TB_PICO_PLATFORM)" in
	rp2350*) echo "($BOARD: an RP2350 board, which rp2040js does not emulate: skipped)"; skipped=1; continue ;;
	esac
	echo "== $BOARD"
	export TB_BOARD=$BOARD TB_BUILD=$BUILD TB_FW=$APPS_DIR
	export TB_LED_MENU=$(setting $BOARD TB_LED_MENU) TB_LED_MENU_ACTIVE_LOW=$(setting $BOARD TB_LED_MENU_ACTIVE_LOW)
	export TB_BUTTON=$(setting $BOARD TB_BUTTON)
	SIZES=$(setting $BOARD TB_FLASH_SIZES)
	for MB in $SIZES; do
		"$TB/test/mkimage" ${MB}m "$W/t2.img" "CONFIG.TXT=$(printf 'timeout = 2\r\ndefault = dirtyJtag.uf2\r\nui = plain\r\n')" $APPS >/dev/null
		"$TB/test/mkimage" ${MB}m "$W/t0.img" "CONFIG.TXT=$(printf 'timeout = 0\r\ndefault = musli.uf2\r\nui = plain\r\n')" $APPS >/dev/null
		FLASH_MB=$MB TB_IMAGE="$W/t2.img" npx tsx demo/tb-scenario.ts || fail=1
		FLASH_MB=$MB TB_IMAGE="$W/t0.img" npx tsx demo/tb-scenario2.ts || fail=1
	done
	if [ "$TB_BUTTON" != 0 ]; then
		MB=$(echo $SIZES | cut -d' ' -f1)
		"$TB/test/mkimage" ${MB}m "$W/t2.img" "CONFIG.TXT=$(printf 'timeout = 2\r\ndefault = dirtyJtag.uf2\r\nui = plain\r\n')" $APPS >/dev/null
		FLASH_MB=$MB TB_IMAGE="$W/t2.img" npx tsx demo/tb-scenario3.ts || fail=1
	fi
	# the full-screen menu, on the smallest size
	MB=$(echo $SIZES | cut -d' ' -f1)
	"$TB/test/mkimage" ${MB}m "$W/tf.img" "CONFIG.TXT=$(printf 'timeout = 3\r\ndefault = dirtyJtag.uf2\r\nui = auto\r\n')" $APPS >/dev/null
	FLASH_MB=$MB TB_IMAGE="$W/tf.img" npx tsx demo/tb-scenario4.ts || fail=1

	# Machdyne BASIC as an app on the Werkzeug (optional; machdyne/basic
	# targets/werkzeug, built with -DPICO_BOARD=machdyne_werkzeug): BASIC_UF2
	# the default build; BASIC_1M_UF2 (-DWZ_FLASH_1MB=ON) and BASIC_UPPER_UF2
	# (-DWZ_TOOLBELT=OFF) if given
	if [ "$BOARD" = werkzeug ] && [ -n "$BASIC_UF2" ]; then
		bimg() { cp "$2" "$W/werkzeug.uf2"; "$TB/test/mkimage" $1 "$3" \
			"CONFIG.TXT=$(printf 'timeout = 0\r\ndefault = werkzeug.uf2\r\nui = plain\r\n')" apps/werkzeug.uf2="$W/werkzeug.uf2" >/dev/null; }
		bimg 4m "$BASIC_UF2" "$W/b4.img"
		FLASH_MB=4 EXPECT=run TB_IMAGE="$W/b4.img" npx tsx demo/tb-basic.ts || fail=1
		bimg 1m "$BASIC_UF2" "$W/b1.img"
		FLASH_MB=1 EXPECT=refused TB_IMAGE="$W/b1.img" npx tsx demo/tb-basic.ts || fail=1
		if [ -n "$BASIC_1M_UF2" ]; then
			bimg 1m "$BASIC_1M_UF2" "$W/b1s.img"
			FLASH_MB=1 EXPECT=run TB_IMAGE="$W/b1s.img" npx tsx demo/tb-basic.ts || fail=1
		fi
		if [ -n "$BASIC_UPPER_UF2" ]; then
			FLASH_MB=4 OLD="$BASIC_UPPER_UF2" NEW="$BASIC_UF2" npx tsx demo/tb-basic2.ts || fail=1
		fi
	fi
	ran=1
done
if [ $ran = 0 ]; then
	[ $skipped = 1 ] && { echo "emulator tests: none for these boards"; exit 0; }
	echo "no board built: cmake -B build/NAME -DTB_BOARD=NAME"; exit 1
fi
[ $fail = 0 ] && echo "emulator tests: all passed" || { echo "emulator tests: FAILED"; exit 1; }
