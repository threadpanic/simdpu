//error: 'f' ends up calling itself, and recursion is not allowed
void f() { g(); }
void g() { f(); }
void main() { f(); }
