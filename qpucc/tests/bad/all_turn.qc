//error: this qbit decides the 'if' around it, so it cannot be turned here
void main() { simd qbit a = 0; if (all(a)) { turn(a, 45.0d); } }
