//answers: 000 011 100 111
// A coin in the condition stays: c follows the coin and a, and b tells it.
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = 0;
    qbit c = 0;
    if (turn(0, 45.0d) || 0) { turn(b, 90.0d); turn(c, 90.0d); }
    putbit(look(a));
    putbit(look(b));
    putbit(look(c));
}
