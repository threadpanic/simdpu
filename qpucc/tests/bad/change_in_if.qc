//error: a qbit decides here, and nobody looked at it. So nobody knows whether 'n' changes, and it cannot be an int
void main() { qbit q = turn(0, 45.0d); int n = 0; if (q) { n = 1; } }
