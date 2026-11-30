#!/bin/bash
# package.sh <output directory>: the packages, built with the SDK
set -euo pipefail
cd "$(dirname "$0")/.."
# shellcheck source=/dev/null
. "$ASTEROID_SDK_ENV"

# From the environment above.
: "${sdk_work:?}"
out=$1
version=$(sdk_version layer/recipes-ride/asteroid-ride/asteroid-ride_git.bb)
root=$sdk_work/root
sdk_cmake . "$sdk_work/build" "$root" -DBUILD_TESTING=OFF \
    -DSYSTEM_UNIT_DIR=lib/systemd/system -DUSER_UNIT_DIR=lib/systemd/user
sdk_text "$root" asteroid-ride COPYING
sdk_ipk .github/packages/asteroid-ride "$root" "$version" "$out"
