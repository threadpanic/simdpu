//answers: 00 11
void main() {
    qbit q = turn(0, 45.0d);
    bit x = look(q);
    putbit(x);
    putbit(look(q));
}
