//int: 8
//answers: 01
// A known choice may stand inside an 'if' with a qbit, also with a return.
int pick(bit b) { if (b) { return 1; } return 0; }
void main() {
    qbit q = turn(0, 90.0d);
    qbit r = 0;
    if (q) {
        for (int i = 0; i < 5; i++) {
            if (pick(i == 2 || i == 3) == 1) { turn(r, 45.0d); }
        }
    }
    putbit(0);
    putbit(look(r));
}
