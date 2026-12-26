//error: this is a qbit, but a simd qbit is needed here
void main() { qbit a = 0; simd qbit b = !a; }
