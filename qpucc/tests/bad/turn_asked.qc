//error: this qbit decides the 'if' around it, so it cannot be turned here
void main() { qbit a = 0; qbit b = 0; if (a && !b) { turn(b, 45.0d); } }
