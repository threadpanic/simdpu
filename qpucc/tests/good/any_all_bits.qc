//answers: 00_00 01_10 10_10 11_11
//lanes: 2
// any and all of bits that were looked at.
void main() {
    simd qbit a = turn(0, 45.0d);
    simd bit x = look(a);
    putbit(x);
    putbit(any(x));
    putbit(all(x));
}
