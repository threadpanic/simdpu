//answers: 00_11_00 01_10_01 10_01_10 11_00_11
//lanes: 2
void main() {
    simd qbit a = turn(0, 45.0d);
    simd qbit c = 1;
    simd qbit d = 0;
    if (a) { turn(c, 90.0d); simd qbit x = 1; } else { }
    if (a) { turn(d, 90.0d); }
    putbit(look(a)); putbit(look(c)); putbit(look(d));
}
