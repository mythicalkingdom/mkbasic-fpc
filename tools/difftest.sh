#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Differential test: every tests/cases/NAME.txt (lines typed into the interpreter) and optional
# NAME.in (answers to INPUT) is run through the JavaScript interpreter and through mkbasic; the
# output and the files left behind must be identical.   tools/difftest.sh [name ...]
cd "$(dirname "$0")/.."
cases=("$@")
if [ ${#cases[@]} -eq 0 ]; then
  for f in tests/cases/*.txt; do cases+=("$(basename "$f" .txt)"); done
fi
pass=0; fail=0; failed=()
for c in "${cases[@]}"; do
  d1=$(mktemp -d); d2=$(mktemp -d)
  cp testing/*.BAS $d1/ 2>/dev/null; cp testing/*.BAS $d2/ 2>/dev/null
  [ -d tests/cases/$c.files ] && cp tests/cases/$c.files/* $d1/ && cp tests/cases/$c.files/* $d2/
  inp=/dev/null; [ -f tests/cases/$c.in ] && inp=tests/cases/$c.in
  timeout 20 node tools/run_js.js tests/cases/$c.txt $inp $d1 > $d1.out 2>$d1.err
  timeout 20 ./build/mkbasic -f $d2 -l tests/cases/$c.txt -i $inp > $d2.out 2>$d2.err
  same=1
  cmp -s $d1.out $d2.out || same=0
  # files left behind
  (cd $d1 && find . -type f | sort | xargs -r md5sum) > $d1.files
  (cd $d2 && find . -type f | sort | xargs -r md5sum) > $d2.files
  cmp -s $d1.files $d2.files || same=0
  if [ $same = 1 ]; then pass=$((pass+1)); else fail=$((fail+1)); failed+=("$c"); echo "=== $c differs"; diff <(cat -A $d1.out) <(cat -A $d2.out) | head -${DIFFLINES:-12}; diff $d1.files $d2.files | head -4; [ -s $d2.err ] && head -3 $d2.err; fi
  rm -rf $d1 $d2 $d1.out $d2.out $d1.err $d2.err $d1.files $d2.files
done
echo "$pass passed, $fail failed ${failed[*]}"
[ $fail -eq 0 ]
