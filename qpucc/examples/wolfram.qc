// Wolfram's axiom: ((a ~~ b) ~~ c) ~~ (a ~~ ((a ~~ c) ~~ a)) is c.
// All three qbits are somewhere in between. The two bits are always the same.
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 30.0d);
    qbit c = turn(0, 1.0r);
    qbit left = ((a ~~ b) ~~ c) ~~ (a ~~ ((a ~~ c) ~~ a));
    putbit(look(left));
    putbit(look(c));
}
