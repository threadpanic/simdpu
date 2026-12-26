//answers: 0000 0010 0100 0110 1000 1011 1100 1110
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    qbit c = turn(0, 45.0d);
    qbit t = 0;
    if (a) { if (b) { } else { if (c) { turn(t, 90.0d); } } }
    putbit(look(a)); putbit(look(b)); putbit(look(c)); putbit(look(t));
}
