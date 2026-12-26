//answers: 000
//lanes: 3
// Keep turning until every lane fell on 0.
void main() {
    simd qbit a = 1;
    watch (any(a)) { look(a); turn(a, 45.0d); look(a); }
    putbit(look(a));
}
