//answers: 1
void half(qbit q) { turn(q, 45.0d); }
bit measure(qbit q) { return look(q); }
void main() {
    qbit q = 0;
    half(q);
    half(q);
    putbit(measure(q));
}
