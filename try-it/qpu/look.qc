// The difference between if and look. Both parts do nothing to a, but looking
// does: with 'if' the last line shows 1 every time, with 'look' it is a coin.
void main() {
    qbit a = turn(0, 45.0d);
    if (a) { }              // try: look (a) { }
    turn(a, 45.0d);
    putbit(look(a));
}
