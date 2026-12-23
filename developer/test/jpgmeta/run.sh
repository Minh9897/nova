#!/bin/sh
# Host test for the preset metadata XMP writer in g9_rating.c.
set -e
cd "$(dirname "$0")/../.."
mkdir -p out/sim
cc -O2 -w -DG9R_HOST -o out/sim/jpgmeta_test src/g9_rating.c test/jpgmeta/test_meta.c
./out/sim/jpgmeta_test
