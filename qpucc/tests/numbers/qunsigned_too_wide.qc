//int: 16
//qunsigned: 4
//output: 20 does not fit in a qunsigned of 4 qbits, use -qunsigned 5 or more
//status: 1
// Cut off, 20 would be 4, and the answer would be yes.
void main() {
    qunsigned x = 4;
    putbit(look(x == 20));
}
