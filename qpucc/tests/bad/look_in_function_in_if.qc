//error: you cannot look inside an 'if' with a qbit, use 'look' instead of 'if'
void f(qbit q) { bit x = look(q); }
void main() { qbit a = 0; qbit b = 0; if (a) { f(b); } }
