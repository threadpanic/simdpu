//error: this is the qbit 'a' itself, and it cannot be copied
void main() { simd qbit a = 0; simd qbit b = a; }
