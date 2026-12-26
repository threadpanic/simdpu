#!/bin/sh
# usage: run.sh path/to/qpucc path/to/qrun source-directory
#
# tests/good/*.qc run 300 times on each machine. The answers that came up
# must be exactly those after //answers: (sorted; a line end counts as a space,
# written here as _). A line //lanes: 4 runs it with -simd 4, //int: 8 with
# -int 8, //qunsigned: 4 with -qunsigned 4, and //args: 1 0 gives values to main.
# In the programs in tests/numbers nothing is left to chance: one run must show
# what is after //output: and end with the exit status after //status:, or 0.
# The programs in examples are also made into an a.out, and run in the way that
# the first ./a.out in their comments says. They must also answer -h and -V.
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
switches() { note "$1" lanes | sed 's/^/-simd /'; note "$1" int | sed 's/^/-int /'
    note "$1" qunsigned | sed 's/^/-qunsigned /'; }
problem() { echo "FAILED $1: $2"; failed=$((failed + 1)); }

for machine in $machines; do
    for file in tests/good/*.qc; do
        count=$((count + 1))
        "$qpucc" -S -m $machine -o "$work/listing" "$file"
        answers=$("$qrun" -n 300 $(switches "$file") "$work/listing" \
            $(note "$file" args) 2>&1 \
            | sed 's/  .*//; s/ /_/g' | tr '\n' ' ' | sed 's/ *$//')
        [ "$answers" = "$(note "$file" answers)" ] \
            || problem "$file" "($machine) gave $answers"
    done
    for file in tests/numbers/*.qc; do
        count=$((count + 1))
        "$qpucc" -m $machine -o "$work/program" "$file"
        "$work/program" $(switches "$file") $(note "$file" args) \
            > "$work/output" 2> "$work/errors"
        status=$?
        answers=$(cat "$work/output" "$work/errors" | grep -v '^usage: ' | tr '\n' ' ' | tr -s ' ' \
            | sed 's/^ //; s/ $//')
        [ "$answers" = "$(note "$file" output)" ] \
            || problem "$file" "($machine) gave $answers"
        wanted=$(note "$file" status)
        [ $status = "${wanted:-0}" ] \
            || problem "$file" "($machine) has exit status $status"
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
        with=$(sed -n 's|^//.*\./a\.out||p' "$file" | head -1 \
            | sed 's/-n [0-9]*//; s/[^0-9]*$//')
        count=$((count + 1))
        "$qpucc" -m $machine "$file" -o "$work/program" \
            && "$work/program" $with > /dev/null \
            && "$work/program" -n 10 $with > /dev/null \
            || problem "$file" "($machine) did not run"
        # These two need no switches and no values.
        "$work/program" -h | grep -q "^usage: $work/program \[-n times\]" \
            || problem "$file" "($machine) has no -h"
        "$work/program" -V | grep -q "^made by qpucc [0-9.]*, -m $machine\$" \
            || problem "$file" "($machine) has no -V"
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
