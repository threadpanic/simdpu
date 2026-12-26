//answers: 0 1
void main() {
    qbit a = turn(0, 45.0d);
    look (a) { }
    turn(a, 45.0d);
    putbit(look(a));
}
