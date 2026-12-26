//answers: 011 101
void main() {
    qbit a = turn(0, 45.0d);
    qbit t = 0; qbit u = 0;
    if (a) { qbit n = !a; if (n) { turn(t, 90.0d); } } else { if (!a) { turn(t, 90.0d); } }
    if (a) { turn(u, 90.0d); } else { turn(u, 90.0d); }
    putbit(look(a)); putbit(look(t)); putbit(look(u));
}
