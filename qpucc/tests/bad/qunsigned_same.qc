//error: both sides are the same qunsigned here, so this would forget something
void add(qunsigned a, qunsigned b) { a = a + b; }
void main() { qunsigned x = 3; add(x, x); }
