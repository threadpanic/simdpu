#!/bin/sh
# usage: run.sh path/to/qpucc path/to/qrun source-directory
#
# tests/good/*.qc run 300 times on each machine. The answers that came up
# must be exactly those after //answers: (sorted; a line end counts as a space,
# written here as _). A line //lanes: 4 runs it with -simd 4.
# The programs in examples are also made into an a.out.
# tests/undo/*.qc is written for each machine, and then undone by the ideal
# instructions in the .s file next to it. If a machine's instructions do what
# they should, every qbit is 0 again, always.
# tests/bad/*.qc must be refused with the message after //error:
qpucc=$1 qrun=$2
cd "$3" || exit 1
work=$(mktemp -d) || exit 1
trap 'rm -rf "$work"' EXIT
failed=0 count=0
machines="ideal ibm ionq quantinuum"

note() { sed -n "s|^//$2: *||p" "$1"; }
lanes() { note "$1" lanes | sed 's/^/-simd /'; }
problem() { echo "FAILED $1: $2"; failed=$((failed + 1)); }

for machine in $machines; do
    for file in tests/good/*.qc; do
        count=$((count + 1))
        "$qpucc" -S -m $machine -o "$work/listing" "$file"
        answers=$("$qrun" -n 300 $(lanes "$file") "$work/listing" 2>&1 \
            | sed 's/  .*//; s/ /_/g' | tr '\n' ' ' | sed 's/ *$//')
        [ "$answers" = "$(note "$file" answers)" ] \
            || problem "$file" "($machine) gave $answers"
    done
    for file in tests/undo/*.qc; do
        count=$((count + 1))
        "$qpucc" -S -m $machine -o "$work/listing" "$file"
        cat "${file%.qc}.s" >> "$work/listing"
        answers=$("$qrun" -n 300 "$work/listing" 2>&1 | sed 's/  .*//')
        case $answers in
            ''|*[!0]*) problem "$file" "($machine) gave $answers" ;;
        esac
    done
    for file in examples/*.qc; do
        simd=$(sed -n 's/^ *simd qbit .*/-simd 8/p' "$file" | head -1)
        count=$((count + 1))
        "$qpucc" -m $machine "$file" -o "$work/program" \
            && "$work/program" > /dev/null \
            && "$work/program" $simd -n 10 > /dev/null \
            || problem "$file" "($machine) did not run"
    done
done

for file in tests/bad/*.qc; do
    count=$((count + 1))
    if "$qpucc" -S "$file" > /dev/null 2> "$work/errors"; then
        problem "$file" "was accepted"
    elif ! grep -qF -- "error: $(note "$file" error)" "$work/errors"; then
        problem "$file" "$(cat "$work/errors")"
    fi
done

echo "$count runs, $failed problems"
[ "$failed" -eq 0 ]
