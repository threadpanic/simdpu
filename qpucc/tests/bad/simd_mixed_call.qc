//error: this mixes one qbit with simd qbits, and a qbit cannot be copied to every lane
qbit f(qbit a, qbit b) { return a ~~ b; }
void main() { simd qbit a = 0; qbit b = 0; simd qbit c = f(a, b); }
