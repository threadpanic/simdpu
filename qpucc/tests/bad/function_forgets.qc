//error: 'a' is a qunsigned, and with this new value it would forget what it was
int f(int a) { a = 5; return a; }
void main() { qunsigned x = 3; qunsigned y = f(x); }
