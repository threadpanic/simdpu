//answers: 111
//lanes: 3
// A function for one qbit runs in every lane, with all that is in it.
qbit or(qbit x, qbit y) { qbit c = !x; qbit d = !y; return c ~~ d; }
qbit one(qbit a) { qbit b = 0; if (a) { turn(b, 90.0d); } else { turn(b, 90.0d); } return or(or(a, b), 0); }
void main() {
    simd qbit a = turn(0, 45.0d);
    putbit(look(one(a)));
}
