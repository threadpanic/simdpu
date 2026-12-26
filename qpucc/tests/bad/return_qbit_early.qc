//error: 'return' must be the last statement of a function that gives a qbit
qbit f(bit b) { if (b) { return 0; } return 1; }
void main() { qbit q = f(1); }
