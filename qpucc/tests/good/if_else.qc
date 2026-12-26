//answers: 00 11
void main() {
    qbit a = turn(0, 45.0d);
    qbit c = 0;
    if (a) { turn(c, 90.0d); } else { turn(c, 45.0d); turn(c, -45.0d); }
    putbit(look(a)); putbit(look(c));
}
