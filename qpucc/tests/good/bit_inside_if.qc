//answers: 000 001 110 111
void main() {
    bit x = look(turn(0, 45.0d));
    qbit a = turn(0, 45.0d);
    qbit t = 0;
    if (a) { if (x) { turn(t, 90.0d); } }
    if (x) { if (a) { turn(t, -90.0d); } }
    if (x) { putbit(1); } else { putbit(0); }
    if (x) { putbit(1); } else { putbit(0); }
    putbit(look(a));
}
