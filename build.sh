#!/bin/sh

CFLAGS="-Wall -Wextra -std=gnu99"
CXXSTD="-std=c++11"
CLIBS="-I./lib/"
CDEBUG="-O0 -ggdb -fsanitize=address -fno-omit-frame-pointer"
CPROFILE="-pg"
CRELEASE="-O3 -march=native"
CC="clang"
CXX="clang++"

SETUP_CMD="rm -r data; cp -rf testdata data"

OUTDIR="./out"
VERBOSE=true
DEBUG=false
SETUP=false

usage() {
  echo "-d --debug     Compile with debug flags"
  echo "-p --profile   Compile with profile flags"
  echo "-s --silent    Compile without unnececary output"
  echo "-t --setup     Setup test data"
  echo "-o --outdir    Set output dir (default: ./out)"
  echo "-c --compiler  Set which compier to use (default: clang)"
  echo "-h --help      Print help"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    "-d"|"--debug") DEBUG=true
      shift
      ;;
    "-p"|"--profile") CFLAGS="$CPROFILE $CFLAGS"
      shift
      ;;
    "-s"|"--silent") VERBOSE=false
      shift
      ;;
    "-c"|"--compiler") CC="$2"
      shift
      shift
      ;;
    "-o"|"--outdir") OUTDIR="$2"
      shift
      shift
      ;;
    "-t"|"--setup") SETUP=true
      shift
      ;;
    "-h"|"--help") usage;
      shift
      exit 1;
      ;;
    "") # pass through
      ;;
    *) echo "Unknown command '$1'";
      shift
      usage;
      exit 1;
  esac
done

set -e

if [ ! -d "$OUTDIR" ]; then
  mkdir -p "$OUTDIR";
fi

if $DEBUG; then
  CFLAGS="$CFLAGS $CDEBUG"
else
  CFLAGS="$CFLAGS $CRELEASE"
fi

sources=$(find ./src -name '*.c')

if $SETUP; then
  echo "Setup"
  rm -rf data;
  cp -rf testdata data
fi

if $VERBOSE; then
  set -x
fi

$CC  $CFLAGS $CSTD $CLIBS -o "$OUTDIR/shredder" $sources
