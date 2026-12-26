//error: nothing can be shown inside an 'if' with a qbit, use 'look' instead of 'if'
void main() { qbit a = 0; if (a) { putbit(1); } }
