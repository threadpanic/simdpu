//answers: 01 10
void main() {
    qbit a = turn(0, 45d);
    qbit c = !a;
    putbit(look(a)); putbit(look(c));
}
