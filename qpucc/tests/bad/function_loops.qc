//error: this is a qbit, but a bit is needed here, like look(q)
int gcd(int a, int b) { while (b != 0) { b = b - 1; } return a; }
void main() { qunsigned x = 3; qunsigned y = gcd(x, x); }
