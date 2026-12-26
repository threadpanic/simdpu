//int: 16
//qunsigned: 2
//answers: 0_3_1_1 1_0_1_2 2_1_1_3 3_2_1_0
// z and w follow x, whatever it is. When x changes later, they do not.
void main() {
    qunsigned x = turn(0, 45.0d);
    qunsigned z = x + 3;
    qunsigned w = 1 + x;
    qunsigned d = w - x;
    printf("%d %d %d ", look(x), look(z), look(d));
    printf("%d", look(w));
}
