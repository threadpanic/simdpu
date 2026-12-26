//lanes: 3
//answers: 000_111_1 001_110_1 010_101_1 011_100_1 100_011_1 101_010_1 110_001_1 111_000_1
void main() {
    simd bit a = look(turn(0, 45.0d));
    putbit(a);
    simd bit b = a;
    a = !a;
    putbit(a);
    putbit(all((a || b) && (a ~~ b)));
}
