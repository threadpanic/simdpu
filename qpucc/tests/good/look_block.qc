//answers: 01 10
void main() {
    qbit q = turn(0, 45.0d);
    look (q) { putbit(1); } else { putbit(0); }
    turn(q, 90.0d);
    putbit(look(q));
}
