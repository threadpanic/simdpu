//answers: 1
void main() {
    // Nobody looked, so after undoing the if the second turn still reaches 1.
    qbit a = turn(0, 45.0d);
    qbit c = 0;
    if (a) { turn(c, 90.0d); }
    if (a) { turn(c, -90.0d); }
    turn(a, 45.0d);
    putbit(look(a));
}
