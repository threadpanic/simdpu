//answers: 0
//lanes: 2
void main() {
    qbit q = 1; bit x = 0;
    watch (q) { simd qbit a = turn(0, 45.0d); simd bit b = look(a); turn(q, 45.0d); }
    putbit(look(q));
}
