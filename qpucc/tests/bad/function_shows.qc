//error: this is a qunsigned, but an int is needed here
int f(int a) { putint(a); return a; }
void main() { qunsigned x = 3; qunsigned y = f(x); }
