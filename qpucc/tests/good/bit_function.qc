//answers: 000 010 101 111
// A function for bits takes qbits too.
bit xor(bit a, bit b) { return (a ~~ b) && (a || b); }
bit pick(bit a) { bit r = 0; if (a) { r = !r; } return r; }
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    qbit c = xor(a, xor(b, b));
    qbit d = pick(b);
    putbit(look(a));
    putbit(look(d));
    putbit(look(c));
}
