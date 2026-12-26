//int: 16
//qunsigned: 3
//answers: 0
// All numbers at once and nothing to tell them apart: no rhythm at all. Doing it
// four times more changes nothing.
void main() {
    qunsigned x = 0;
    qft(x);
    qft(x);
    qft(x);
    qft(x);
    printf("%d", look(x));
}
