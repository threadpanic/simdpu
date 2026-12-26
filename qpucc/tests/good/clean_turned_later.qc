//answers: 00 10 11
// a is turned after a helper looked at it. That helper cannot be cleaned, and
// must not be spoiled either: c is 1 only if a was 1 before and is 1 after.
qbit twice(qbit a) {
    qbit before = a && 1;
    turn(a, 45.0d);
    return before && a;
}
void main() {
    qbit a = turn(0, 45.0d);
    qbit c = 0;
    if (twice(a)) { turn(c, 90.0d); }
    putbit(look(a));
    putbit(look(c));
}
