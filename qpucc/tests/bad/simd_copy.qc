//error: this is the qbit 'a' itself, and a qbit cannot be copied
void main() { simd qbit a = 0; simd qbit b = a; }
