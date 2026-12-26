//answers: 0
void main() {
    // c is new in every round, whatever the round before left in it.
    qbit q = 1; qbit wrong = 0;
    watch (q) {
        qbit c = 0;
        if (c) { turn(wrong, 90.0d); }
        turn(c, 90.0d);
        turn(q, 45.0d);
    }
    putbit(look(wrong));
}
