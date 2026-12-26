//answers: 11111111
// More than 20 qbits, but they do not all depend on each other.
qbit pair(qbit a) { qbit b = 0; if (a) { turn(b, 90.0d); } return a ~~ (b ~~ b); }
void main() {
    qbit a0 = turn(0, 45.0d); qbit r0 = pair(a0); putbit(look(r0));
    qbit a1 = turn(0, 45.0d); qbit r1 = pair(a1); putbit(look(r1));
    qbit a2 = turn(0, 45.0d); qbit r2 = pair(a2); putbit(look(r2));
    qbit a3 = turn(0, 45.0d); qbit r3 = pair(a3); putbit(look(r3));
    qbit a4 = turn(0, 45.0d); qbit r4 = pair(a4); putbit(look(r4));
    qbit a5 = turn(0, 45.0d); qbit r5 = pair(a5); putbit(look(r5));
    qbit a6 = turn(0, 45.0d); qbit r6 = pair(a6); putbit(look(r6));
    qbit a7 = turn(0, 45.0d); qbit r7 = pair(a7); putbit(look(r7));
}
