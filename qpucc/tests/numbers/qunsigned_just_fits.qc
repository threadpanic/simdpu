//int: 16
//qunsigned: 4
//output: 0 15 9
// A qunsigned has no sign, so 15 fits in 4 qbits. The 16 after the % never becomes a
// qunsigned.
void main() {
    qunsigned x = 15;
    qunsigned y = x + 1;
    qunsigned z = x * 7 % 16;
    printf("%d %d %d", look(y), look(x), look(z));
}
