//int: 16
//qunsigned: 3
//answers: 0 2 4 6
// y counts to 4 and starts again. So the same y comes back every 4 steps, and the
// peaks are at 0/4, 1/4, 2/4 and 3/4 of 8.
void main() {
    qunsigned x = turn(0, 45.0d);
    qunsigned y = x && 3;
    qft(x);
    printf("%d", look(x));
}
