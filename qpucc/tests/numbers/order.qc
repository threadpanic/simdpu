//int: 8
//output: 5 5 7 6 7 13 6 127 -128 11111101 11 0%
int same(int n) { return n; }
void main() {
    int i = 5;
    printf("%d %d ", i, i++);
    printf("%d %d ", ++i, --i);
    printf("%d ", same(i) + 1);
    int j = same(i) + i++;
    printf("%d %d ", j - 1 + 2, same(i) - 1);
    printf("%d %d %b ", 100 + 27, 127 + 1, 0 - 3);
    printf("%b%b %d%%\n", true, 1 == 1, 0);
}
