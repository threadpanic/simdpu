//answers: 1111
// Each round has helpers. Without cleaning there would be far more than 20.
void round(qbit a, qbit b, qbit c, qbit d) {
    if (a && b && c && d) { }
    if (!a && !b && !c && !d) { }
}
void four(qbit a, qbit b, qbit c, qbit d) {
    round(a, b, c, d); round(a, b, c, d); round(a, b, c, d); round(a, b, c, d);
}
void main() {
    qbit a = turn(0, 45.0d); qbit b = turn(0, 45.0d);
    qbit c = turn(0, 45.0d); qbit d = turn(0, 45.0d);
    four(a, b, c, d);
    turn(a, 45.0d); turn(b, 45.0d); turn(c, 45.0d); turn(d, 45.0d);
    putbit(look(a)); putbit(look(b)); putbit(look(c)); putbit(look(d));
}
