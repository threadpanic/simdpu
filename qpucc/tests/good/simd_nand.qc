//answers: 00_00_11 00_01_11 00_10_11 00_11_11 01_00_11 01_01_10 01_10_11 01_11_10 10_00_11 10_01_11 10_10_01 10_11_01 11_00_11 11_01_10 11_10_01 11_11_00
//lanes: 2
void main() {
    simd qbit a = turn(0, 45.0d);
    simd qbit b = turn(0, 45.0d);
    simd qbit c = a ~~ b;
    putbit(look(a)); putbit(look(b)); putbit(look(c));
}
