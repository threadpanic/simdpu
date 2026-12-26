//answers: 0
void main() {
    qbit q = 0;
    watch (q) { putbit(1); }
    putbit(look(q));
}
