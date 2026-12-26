//answers: 00 11
void set(qbit q) { turn(q, 45.0d); turn(q, 45.0d); }
void main() {
    qbit a = turn(0, 45.0d);
    qbit t = 0;
    if (a) { set(t); }
    putbit(look(a)); putbit(look(t));
}
