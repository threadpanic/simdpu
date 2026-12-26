//error: this mixes one qbit with simd qbits, and a qbit cannot be copied to every lane
void main() { simd qbit a = 0; qbit b = 0; simd qbit c = a ~~ b; }
