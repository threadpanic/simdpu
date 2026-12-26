//int: 16
//qunsigned: 3
//answers: 5_1 6_0
// Every step has a way back, so at the end only the coin is left.
void main() {
    qbit coin = turn(0, 45.0d);
    qunsigned x = 5;
    if (!coin) { x = !(x + 3) - 1; }        // 5 + 3 is 0, then 7, then 6
    qbit back = 0;
    if (coin && x == 5) { back = !back; }
    printf("%d ", look(x));
    putbit(look(back));
}
