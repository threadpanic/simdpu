//lanes: 2
//answers: 00_11_1 01_10_1 10_01_1 11_00_1
bit not(bit a) { return a ~~ a; }
void main() {
    simd qbit a = turn(0, 45.0d);
    simd qbit b = not(a);
    simd bit seen = look(a);
    putbit(seen);
    simd bit other = look(b);
    putbit(other);
    putbit(all(seen ~~ other));
}
