//answers: 0001 1111
// r starts as what was seen, and s as a bit that is always 1.
void main() {
    qbit c = turn(0, 45.0d);
    bit b = look(c);
    qbit r = b;
    if (r) { turn(c, 90.0d); }
    bit one = 1;
    qbit s = one;
    qbit t = 0;
    if (s) { qbit u = b; if (u) { turn(t, 90.0d); } }
    if (c) { turn(t, 90.0d); }
    putbit(b); putbit(look(r)); putbit(look(t)); putbit(look(s));
}
