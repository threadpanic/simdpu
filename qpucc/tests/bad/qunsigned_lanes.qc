//error: an 'if' with simd qbits only works on simd qbits
void main() { simd qbit q = 0; qunsigned x = 3; if (q) { x++; } }
