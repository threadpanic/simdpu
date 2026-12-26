// Turn twice: always 1. Take away the // in the middle to look in between, and
// it is a coin.
void main() {
    qbit q = 0;
    turn(q, 45.0d);
    // look(q);
    turn(q, 45.0d);
    putbit(look(q));
}
