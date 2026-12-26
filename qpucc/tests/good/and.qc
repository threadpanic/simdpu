//answers: 000 010 100 111
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    qbit c = a && b;
    putbit(look(a)); putbit(look(b)); putbit(look(c));
}
