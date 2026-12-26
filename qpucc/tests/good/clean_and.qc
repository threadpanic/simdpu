//answers: 11
// The 'if' does nothing, and must leave no trace: 45 and 45 is 90.
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    if (a && b) { }
    if (!a || b) { } else { }
    turn(a, 45.0d);
    turn(b, 45.0d);
    putbit(look(a));
    putbit(look(b));
}
