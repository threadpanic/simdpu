//error: this is an int, but the function runs in every lane here, and there are no simd ints
bit f(bit b) { int n = 5; return b; }
void main() { simd bit b = 0; simd bit c = f(b); }
