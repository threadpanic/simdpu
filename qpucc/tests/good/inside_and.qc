//answers: 000 010 100 111
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = turn(0, 45.0d);
    qbit t = 0;
    if (a) { qbit c = a && b; if (c) { turn(t, 90.0d); } }
    else { qbit c = b && a; if (c) { turn(t, 90.0d); } }
    putbit(look(a)); putbit(look(b)); putbit(look(t));
}
