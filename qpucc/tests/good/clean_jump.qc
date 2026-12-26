//answers: 00 11
// The condition calls a function that chooses with a bit.
qbit choose(qbit a, bit x) {
    qbit r = 0;
    if (x) { if (a && 1) { turn(r, 90.0d); } }
    return r;
}
void main() {
    qbit a = turn(0, 45.0d);
    qbit c = 0;
    if (choose(a, look(turn(0, 90.0d)))) { turn(c, 90.0d); }
    putbit(look(a));
    putbit(look(c));
}
