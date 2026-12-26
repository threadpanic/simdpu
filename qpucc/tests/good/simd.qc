//answers: 00_11 01_10 10_01 11_00
//lanes: 2
qbit not(qbit a) { return a ~~ a; }
void main() {
    simd qbit a = turn(0, 45.0d);
    simd qbit b = not(a);
    putbit(look(a));
    putbit(look(b));
}
