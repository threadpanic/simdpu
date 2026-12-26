//error: this is a qbit, but a simd qbit or a simd bit is needed here
void main() { qbit a = 0; if (any(a)) { } }
