//answers: 0
void main() {
    qbit q = 1;
    watch (q) { turn(q, 45.0d); }
    putbit(look(q));
}
