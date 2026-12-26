//answers: 00_00_00 00_01_01 00_10_10 00_11_11 01_00_01 01_01_01 01_10_11 01_11_11 10_00_10 10_01_11 10_10_10 10_11_11 11_00_11 11_01_11 11_10_11 11_11_11
//lanes: 2
void main() {
    simd qbit a = turn(0, 45.0d);
    simd qbit b = turn(0, 45.0d);
    simd qbit c = a || b;
    putbit(look(a)); putbit(look(b)); putbit(look(c));
}
