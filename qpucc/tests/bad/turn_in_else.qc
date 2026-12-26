//error: this qbit decides the 'if' around it, so it cannot be turned here
void main() { qbit a = 0; if (a) { } else { turn(a, 45.0d); } }
