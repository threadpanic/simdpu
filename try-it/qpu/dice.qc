// An honest die. Three coins make a number from 0 to 7, one digit each. A die
// has only six sides, so 6 and 7 do not count: throw again.
//
//     ./a.out -int 8 -n 6000
//
// The numbers are ordinary ones. Only the coin is quantum, and looking is how it
// gets from there to here.

bit coin() {
    return look(turn(0, 45.0d));
}

int throw() {
    int n = 0;
    do {
        n = 0;
        for (int i = 0; i < 3; i++) {
            n = n << 1;                 // make room for one more digit
            if (coin()) { n++; }
        }
    } while (n > 5);
    return n + 1;
}

void main() {
    printf("%d\n", throw());
}
