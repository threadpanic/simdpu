//answers: 1111_0000
//lanes: 4
// The word in front of the function, plain bits inside.
simd bit same(bit b) { return b; }
void main() {
    putbit(same(1));
    simd bit x = same(0);
    putbit(x);
}
