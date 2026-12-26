//answers: 01 11
// The helper r in the condition is cleaned up, so the two halves of q meet again.
qbit both(qbit q, bit b) { qbit r = b; return q && r; }
void main() {
    bit b = look(turn(0, 45.0d));
    qbit q = turn(0, 45.0d);
    qbit t = 0;
    if (both(q, b)) { }
    turn(q, 45.0d);
    putbit(b); putbit(look(q));
}
