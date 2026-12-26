//int: 6
//output: 100 does not fit in an int of 6 bits, use -int 8 or more
//status: 1
void main() {
    printf("start ");
    for (int n = 2; n < 100; n++) { putint(n); }
}
