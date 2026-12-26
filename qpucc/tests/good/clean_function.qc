//answers: 11
// Helpers in a function that the condition calls are cleaned too.
qbit xor(qbit a, qbit b) { return (a || b) && (a ~~ b); }
qbit pick(qbit c, qbit a, qbit b) {
    qbit x = a && b;
    if (c) { qbit y = x !! a; } else { qbit z = !b; }
    return x || c;
}
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    if (pick(a, b, a)) { }
    if (xor(b, a)) { }
    turn(a, 45.0d);
    turn(b, 45.0d);
    putbit(look(a));
    putbit(look(b));
}
