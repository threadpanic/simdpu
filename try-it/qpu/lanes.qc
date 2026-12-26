// simd: one instruction, many lanes. Choose how many when you run it, for
// example ./a.out -simd 64.
// Every lane tosses its own coin, and b is always the opposite of a.
qbit not(qbit a) {
    return a ~~ a;
}

void main() {
    simd qbit a = turn(0, 45.0d);
    simd qbit b = not(a);
    putbit(look(a));
    putbit(look(b));
}
