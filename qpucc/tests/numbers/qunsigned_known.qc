//int: 9
//qunsigned: 8
//output: 8 9 255 254 4 7 0 92 7
int plus_two(int n) { n = n + 2; return n; }
void main() {
    qunsigned x = 0;
    printf("%d %d ", width(x), width(5));
    x--;
    printf("%d ", look(x));
    qunsigned y = plus_two(x) + 253;
    printf("%d ", look(y));
    y = !y + 3;
    printf("%d ", look(y));
    y = y + x - 254;
    printf("%d ", look(y) + 2);
    printf("%b ", look(y == 3));
    qunsigned z = y * 169 % 251 && 255;
    printf("%d ", look(z) + 0);
    printf("%d", look(turn(y, 180.0d)) + 2);
}
