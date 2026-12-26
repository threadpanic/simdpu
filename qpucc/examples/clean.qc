// The 'if' needs a helper for a && b, and cleans it up. So it leaves no trace,
// and 45 and 45 is 90: always 11.
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    if (a && b) { }         // try: qbit c = a && b;
    turn(a, 45.0d);
    turn(b, 45.0d);
    putbit(look(a));
    putbit(look(b));
}
