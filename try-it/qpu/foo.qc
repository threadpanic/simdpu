// The same operators as in the bit language, and turn.
qbit foo(qbit a, qbit b) {
    return turn(a, 45.0d) || !b;
}

void main() {
    qbit a = 0;
    qbit b = 1;
    qbit c = foo(a, b);
    putbit(look(a));
    putbit(look(b));
    putbit(look(c));
}
