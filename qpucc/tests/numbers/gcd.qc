//int: 16
//args: 84 36
//output: 12 84 36
int gcd(int a, int b) {
    while (b != 0) { int rest = a % b; a = b; b = rest; }
    return a;
}
void main(int a, int b) { printf("%d %d %d\n", gcd(a, b), a, b); }
