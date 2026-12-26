//answers: 0 1
// The answer of a ~~ a remembers a, so the second turn does not reach 1.
void main() {
    qbit a = turn(0, 45.0d);
    qbit b = a ~~ a;
    turn(a, 45.0d);
    putbit(look(a));
}
