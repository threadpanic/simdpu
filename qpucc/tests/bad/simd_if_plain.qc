//error: an 'if' with simd qbits only works on simd qbits, and one with a plain qbit only on plain ones
void main() { simd qbit a = 0; qbit b = 0; if (a) { turn(b, 45.0d); } }
