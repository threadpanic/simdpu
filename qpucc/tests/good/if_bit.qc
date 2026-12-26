//answers: 00 11
void main() {
    bit x = look(turn(0, 45.0d));
    putbit(x);
    if (x) { putbit(1); } else { putbit(0); }
}
