//answers: 00000 00010 00100 00110 01000 01010 01100 01110 10000 10010 10100 10110 11000 11010 11100 11111
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    qbit c = turn(0, 45.0d);
    qbit d = turn(0, 45.0d);
    qbit t = 0;
    if (a) { if (b) { if (c) { if (d) { turn(t, 90.0d); } } } }
    putbit(look(a)); putbit(look(b)); putbit(look(c)); putbit(look(d)); putbit(look(t));
}
