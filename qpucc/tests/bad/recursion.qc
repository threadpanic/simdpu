//error: 'f' ends up calling itself, and recursion is not allowed
void f() { f(); }
void main() { f(); }
