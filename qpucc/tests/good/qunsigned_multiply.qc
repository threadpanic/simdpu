//int: 16
//qunsigned: 4
//answers: 1_1 4_13
// y * a % n in place, with the factor on either side: 7 * 49 is 343, and 13 is left.
void main() {
    qunsigned x = 1;
    if (turn(0, 45.0d)) { x = x * 4 % 15; }
    qunsigned y = 1;
    if (x == 4) { y = 7 * y % 15; }
    if (any(x && 4)) { y = y * 49 % 15; }
    printf("%d %d", look(x), look(y));
}
