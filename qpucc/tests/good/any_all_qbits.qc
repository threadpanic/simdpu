//answers: 00_00 01_10 10_10 11_11
//lanes: 2
// The same, but asked without looking.
void main() {
    simd qbit a = turn(0, 45.0d);
    qbit some = any(a);
    qbit every = all(a);
    putbit(look(a));
    putbit(look(some));
    putbit(look(every));
}
