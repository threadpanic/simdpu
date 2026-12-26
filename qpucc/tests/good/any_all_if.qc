//answers: 000_00 001_00 010_00 011_00 100_00 101_00 110_00 111_11
//lanes: 3
void main() {
    simd qbit a = turn(0, 45.0d);
    qbit t = 0;
    qbit u = 0;
    qbit on = 1;
    if (all(a)) { turn(t, 90.0d); }
    if (on) { if (any(a)) { if (all(a) && any(a)) { turn(u, 90.0d); } } }
    putbit(look(a));
    putbit(look(t));
    putbit(look(u));
}
