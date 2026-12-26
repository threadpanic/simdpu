//answers: 0110
// Called twice in one expression, and defined below main.
void main() {
    qbit a = 0; qbit b = 1;
    qbit c = or(or(a, a), or(b, 0));
    putbit(look(a)); putbit(look(b)); putbit(look(c));
    putbit(0);
    // names inside a function do not clash with those here
}
qbit or(qbit x, qbit y) { qbit c = !x; qbit d = !y; return c ~~ d; }
