// Toss a coin until it lands on 0. The number of ones is the number of rounds.
void main() {
    qbit q = 1;
    watch (q) {
        putbit(1);
        turn(q, 45.0d);
    }
}
