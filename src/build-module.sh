#!/bin/bash
set -euo pipefail
export GIT_OPTIONAL_LOCKS=0 SOURCE_DATE_EPOCH=1797564000
export GIT_CONFIG_COUNT=3
export GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0=/inputs
export GIT_CONFIG_KEY_1=safe.directory GIT_CONFIG_VALUE_1=/inputs/lib/Atmosphere-libs
export GIT_CONFIG_KEY_2=safe.directory GIT_CONFIG_VALUE_2=/inputs/lib/libnx
mkdir -p /work/lib/Atmosphere-libs /work/lib/libnx /vol/precancel
git -C /inputs archive 152dd872986a048cc9fc2c7eb03ca34a897958e6 Makefile mc_mitm | tar x -C /vol/precancel
git -C /inputs/lib/Atmosphere-libs archive d3083af1827cd6ca2a96feb9316eb85cd01bae1f | tar x -C /work/lib/Atmosphere-libs
git -C /inputs/lib/libnx archive dbcc1beafc6b47b5ffbeb8ba82463a7d45da40bb | tar x -C /work/lib/libnx
cd /vol/precancel
ln -s /work/lib lib
git apply /src/missioncontrol-wake-release.patch
git apply /src/missioncontrol-wake-portable.patch
ln -s /inputs/.git .git
ln -s /inputs/lib/Atmosphere-libs/.git /work/lib/Atmosphere-libs/.git
ln -s /inputs/.git /work/.git
trap 'tail -n 20 /tmp/build.log >&2' ERR
make -W .git/HEAD mcmitm_version.cpp GIT_TAG=v0.14.0 GIT_HASH=152dd87 GIT_BRANCH="wake-portable" BUILD_DATE=2026-12-18 >/tmp/build.log 2>&1
make -C /work/lib/Atmosphere-libs/libstratosphere -j10 -f libstratosphere.mk ATMOSPHERE_GIT_BRANCH= ATMOSPHERE_GIT_REVISION=-d3083af ATMOSPHERE_GIT_HASH=d3083af1827cd6ca >>/tmp/build.log 2>&1
make -C mc_mitm -j10 ATMOSPHERE_CHECKED_LIBSTRATOSPHERE=1 ATMOSPHERE_GIT_BRANCH= ATMOSPHERE_GIT_REVISION=-152dd87-dirty ATMOSPHERE_GIT_HASH=152dd872986a048c >>/tmp/build.log 2>&1
cat mc_mitm/out/nintendo_nx_arm64_armv8a/release/mc_mitm.nsp | base64 -w0
