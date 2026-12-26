//int: 16
//qunsigned: 2
//answers: 3_1
// Conditions with arithmetic leave nothing behind: x can still be turned back.
void main() {
    qunsigned x = turn(0, 45.0d);
    qbit t = 0;
    if (x + 1 == 2) { t = !t; }
    if (any(x * 1 % 4 && 1) && !any(x && 2)) { t = !t; }
    turn(x, 45.0d);
    printf("%d ", look(x));
    putbit(look(!t));
}
