//error: 'f' ends up calling itself, and recursion is not allowed
int f(int a) { return f(a); }
void main() { qunsigned x = 3; qunsigned y = f(x); }
