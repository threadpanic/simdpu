//int: 16
//qunsigned: 4
//answers: 5
// Twice the transform turns x into -x, so this is the way back that Grammar.md gives.
void main() {
    qunsigned x = 5;
    qft(x);
    qft(x);
    x = !x + 1;
    printf("%d", look(x));
}
