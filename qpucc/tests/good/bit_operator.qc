//answers: 0101 1000
// Operators on bits, and between a bit and a qbit.
void main() {
    bit x = look(turn(0, 45.0d));
    qbit r = !x;
    putbit(x);
    putbit(look(r));
    putbit(x && !x);
    putbit(look(!x && r));
}
