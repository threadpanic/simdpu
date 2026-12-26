//int: 16
//qunsigned: 2
//answers: 0_1_0 1_3_0 2_1_1 3_3_1
// Written for an int. b and r change, so they get qbits of their own; x stays.
int odd_or_even(int a) {
    int b = 1;
    int r = a;
    for (int i = 0; i < 3; i++) { r = r - 1; }
    if (any(a && 1)) { b = b + 2; }
    return b;
}
bit high(int a) { return any(a && 2); }
void main() {
    qunsigned x = turn(0, 45.0d);
    qunsigned y = odd_or_even(x);
    qbit h = high(x);
    printf("%d %d %b", look(x), look(y), look(h));
}
