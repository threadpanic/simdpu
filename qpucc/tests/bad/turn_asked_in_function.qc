//error: this qbit decides the 'if' around it, so it cannot be turned here
qbit xor(qbit a, qbit b) { return (a || b) && (a ~~ b); }
void main() { qbit a = 0; qbit b = 0; if (xor(a, b)) { } else { turn(b, 45.0d); } }
