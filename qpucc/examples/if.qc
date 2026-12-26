// 'if' with a qbit: nobody looks, so both happen. c follows a, and in the end
// they are always the same.
void main() {
    qbit a = turn(0, 45.0d);
    qbit c = 0;
    if (a) { turn(c, 90.0d); }
    putbit(look(a));
    putbit(look(c));
}
