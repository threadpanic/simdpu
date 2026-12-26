#!/bin/sh
# usage: run.sh path/to/bpucc source-directory path/to/bitrun
#
# tests/good/*.bit must compile, run and match the comments at their top:
#   //lanes: 8       run it with -simd 8 (optional)
#   //int: 16        run it with -int 16 (optional)
#   //args: 1 0      parameters for main (optional)
#   //input: 1 0     what the user types (optional)
#   //output: 1      what the program prints, all lines joined by spaces
#   //status: 0      its exit status
# Each one runs on all four machines, and so does its listing (bpucc -S), which
# may only use the instructions that the machine has.
# The programs in examples must also answer -h and -V.
# tests/bad/*.bit must be refused with the message after //error:
bpucc=$1 bitrun=$3
cd "$2" || exit 1
work=$(mktemp -d) || exit 1
trap 'rm -rf "$work"' EXIT
failed=0 count=0

note() { sed -n "s|^//$2: *||p" "$1"; }
switches() { note "$1" lanes | sed 's/^/-simd /'; note "$1" int | sed 's/^/-int /'; }
problem() { echo "FAILED $1: $2"; failed=$((failed + 1)); }

check_instructions() {
    case $2 in
        nand) others='nor|not|and|or' ;;
        nor)  others='nand|not|and|or' ;;
        bool) others='nand|nor' ;;
        all)  return ;;
    esac
    ! grep -qE "^ +v?i?($others) " "$work/listing" \
        || problem "$1" "listing uses what the $2 machine lacks"
}

# shellcheck disable=SC2046
for file in tests/good/*.bit; do
    for machine in nand nor bool all; do
        count=$((count + 1))
        if ! "$bpucc" -m $machine \
                -o "$work/program" "$file" 2> "$work/errors"; then
            problem "$file" "$(cat "$work/errors")"
            continue
        fi
        note "$file" input | "$work/program" $(switches "$file") $(note "$file" args) \
            > "$work/output" 2> "$work/errors"
        status=$?
        output=$(tr '\n' ' ' < "$work/output" | sed 's/ *$//')
        [ "$output" = "$(note "$file" output)" ] \
            || problem "$file" "($machine) printed '$output'"
        [ "$status" = "$(note "$file" status)" ] \
            || problem "$file" "($machine) status $status"

        "$bpucc" -S -m $machine \
            -o "$work/listing" "$file" || problem "$file" "no listing"
        check_instructions "$file" $machine
        note "$file" input | "$bitrun" "$work/listing" $(switches "$file") $(note "$file" args) \
            > "$work/output" 2> "$work/errors"
        status=$?
        output=$(tr '\n' ' ' < "$work/output" | sed 's/ *$//')
        [ "$output" = "$(note "$file" output)" ] \
            || problem "$file" "($machine) listing printed '$output'"
        [ "$status" = "$(note "$file" status)" ] \
            || problem "$file" "($machine) listing status $status"
    done
done

for file in tests/bad/*.bit; do
    count=$((count + 1))
    if "$bpucc" -C "$file" > /dev/null 2> "$work/errors"; then
        problem "$file" "was accepted"
    elif ! grep -qF -- "error: $(note "$file" error)" "$work/errors"; then
        problem "$file" "$(cat "$work/errors")"
    fi
done

for file in examples/*.bit; do
    simd=$(sed -n 's/^ *simd [bi][in]t .*/-simd 8/p' "$file" | head -1)
    # An int in the program, not in a comment.
    sed 's|//.*||' "$file" | grep -qw int && simd="$simd -int 16"
    for machine in nand nor bool all; do
        count=$((count + 1))
        "$bpucc" -m $machine -o "$work/program" "$file" \
            || problem "$file" "($machine) did not compile"
        # These two need no switches and no values.
        "$work/program" -h | grep -q "^usage: $work/program" \
            || problem "$file" "($machine) has no -h"
        "$work/program" -V | grep -q "^made by bpucc [0-9.]*, -m $machine\$" \
            || problem "$file" "($machine) has no -V"
        "$bpucc" -S -m $machine -o "$work/listing" "$file" \
            || problem "$file" "($machine) no listing"
        check_instructions "$file" $machine
        for input in "" "11110000 11001100 10101010" "0 1 1 0 1 1 1 0 0 1 1 0 1 1 1 0 0 0 1 1 0 1 0 0"; do
            echo "$input" | timeout 20 "$work/program" $simd > "$work/one" 2> /dev/null
            one=$?
            echo "$input" | timeout 20 "$bitrun" "$work/listing" $simd > "$work/two" 2> /dev/null
            two=$?
            { [ $one = $two ] && cmp -s "$work/one" "$work/two"; } \
                || problem "$file" "($machine) program and listing differ"
        done
    done
done

echo "$count runs, $failed problems"
[ "$failed" -eq 0 ]
