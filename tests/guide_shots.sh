#!/bin/bash
# Takes the screenshots of the Scheduler chapter of the users guide and puts them into
# ain_users_guide/images_v4. It runs at any time of the day: the site is put where the night has
# just begun, so the night plan shows the whole night.
#
#   ./guide_shots.sh                 # builds the committed HEAD, takes the shots, installs them
#   ./guide_shots.sh -n              # takes them, but leaves the guide alone (see the printed folder)
#   AIN_BIN=/path/ain_imager ./guide_shots.sh   # with that binary, nothing is built
#   SITE_LATITUDE=41.69 SITE_LONGITUDE=24.74 ./guide_shots.sh   # a site of your own, at night there
#   WAIT_HOURS=6 ./guide_shots.sh    # how long the night runs before the shots, 4 hours by default
#
# By default the latitude is 42.7 and the longitude the one where it is 18:45 local solar time now,
# the start of a winter night, with the winter targets of the sample tasks up in the evening. The
# night then runs for WAIT_HOURS in real time, so tasks finish one after the other, and the shots
# are taken while the next one runs.
#
# The shots are taken from the committed code, built in a worktree in tests/build/guide_head, so
# changes that are not committed are not in them. Like the tests, AIN runs without a display and
# with its own server in a network namespace of its own: no real server is seen or changed.

TESTS_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT_DIR=$(dirname "$TESTS_DIR")
export TESTS_DIR ROOT_DIR
export INDIGO_ROOT=${INDIGO_ROOT:-$ROOT_DIR/indigo}
export BUILD_DIR=$TESTS_DIR/build
export AIN_TEST_REAL_HOME=$HOME
export SITE_LATITUDE=${SITE_LATITUDE:-42.7}
# the longitude where the local solar time is 18:45 now, between -180 and 180
dusk_longitude() {
	local now
	now=$(date -u +%s)
	awk -v now="$now" 'BEGIN { hours = (now % 86400) / 3600; lon = (18.75 - hours) * 15; while (lon > 180) lon -= 360; while (lon < -180) lon += 360; printf "%.1f", lon }'
}
export SITE_LONGITUDE=${SITE_LONGITUDE:-$(dusk_longitude)}

INSTALL=1
while getopts "n" option; do
	case $option in
		n) INSTALL=0 ;;
		*) sed -n '2,17p' "$0"; exit 2 ;;
	esac
done

die() {
	echo "$*" >&2
	exit 1
}

# the committed HEAD in a worktree; the built external libraries and INDIGO are the ones of this tree
build_head() {
	local tree=$BUILD_DIR/guide_head
	if [ -d "$tree" ]; then
		git -C "$tree" checkout -q --detach "$(git -C "$ROOT_DIR" rev-parse HEAD)" || die "can not update $tree"
	else
		mkdir -p "$BUILD_DIR"
		git -C "$ROOT_DIR" worktree add -q --detach "$tree" HEAD || die "can not create the worktree $tree"
	fi
	rm -rf "$tree/external" "$tree/indigo"
	ln -s "$ROOT_DIR/external" "$tree/external"
	ln -s "$(readlink -f "$ROOT_DIR/indigo")" "$tree/indigo"
	echo "building $(git -C "$tree" log -1 --format='%h %s' | cut -c1-80)"
	(cd "$tree/ain_imager_src" && qmake -o Makefile.ain_imager ain_imager.pro > /dev/null && make -f Makefile.ain_imager -j"$(nproc)" > "$BUILD_DIR/guide_head.log" 2>&1) || die "the build failed, see $BUILD_DIR/guide_head.log"
	AIN_BIN=$tree/ain_imager_src/ain_imager
}

[ -n "$AIN_BIN" ] || build_head
export AIN_BIN
[ -x "$AIN_BIN" ] || die "no $AIN_BIN"
make -C "$TESTS_DIR" -s > /dev/null || die "the test helpers do not build"

export CASE_DIR=$(mktemp -d "${TMPDIR:-/tmp}/ain_guide_shots.XXXXXX")
mkdir -p "$CASE_DIR/home" "$CASE_DIR/shots"
echo "site $SITE_LATITUDE $SITE_LONGITUDE, work folder $CASE_DIR"
unshare -rn bash -c '. "$TESTS_DIR/lib/common.sh"; . "$TESTS_DIR/guide/scheduler_shots.sh"' shots 2>&1 | tee "$CASE_DIR/result.txt"
[ "${PIPESTATUS[0]}" = 0 ] || die "the shots failed, see $CASE_DIR"

if [ $INSTALL = 1 ]; then
	cp "$CASE_DIR"/shots/scheduler_*.png "$ROOT_DIR/ain_users_guide/images_v4/"
	echo "installed into ain_users_guide/images_v4:"
	git -C "$ROOT_DIR" status --short -- ain_users_guide/images_v4
else
	echo "the shots are in $CASE_DIR/shots"
fi
