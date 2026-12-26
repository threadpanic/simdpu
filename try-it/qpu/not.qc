// not(a) is a ~~ a, as in the bit language. Here a is half 0, half 1, and the
// answer is always the opposite: 01 or 10.
qbit not(qbit a) {
    return a ~~ a;
}

void main() {
    qbit a = turn(0, 45.0d);
    qbit b = not(a);
    putbit(look(a));
    putbit(look(b));
}
