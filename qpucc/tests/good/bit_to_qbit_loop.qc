//answers: 1
// A new qbit every round.
void main() {
    qbit coin = turn(0, 45.0d);
    do {
        bit b = look(coin);
        qbit r = b;
        if (!r) { turn(coin, 45.0d); }
        if (r) { turn(coin, -45.0d); }
        turn(r, 45.0d);
    } watch (coin);
    putbit(1);
}
