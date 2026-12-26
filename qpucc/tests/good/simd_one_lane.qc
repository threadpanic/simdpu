//answers: 0 1
// Without -simd a program has one lane.
void main() {
    simd qbit a = turn(0, 45.0d);
    putbit(look(a));
}
