//error: a qbit decides here, and nobody looked at it. So nobody knows whether 'b' changes, and it cannot be a bit
void main() { qbit q = turn(0, 45.0d); bit b = 0; if (q) { b = 1; } }
