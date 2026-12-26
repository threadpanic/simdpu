//error: this asks all lanes together, but the function runs in every lane
qbit f(qbit a) { simd qbit b = 0; return a && any(b); }
void main() { simd qbit a = 0; simd qbit c = f(a); }
