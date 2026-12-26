//error: nothing can be shown inside an 'if' with a qbit
void main() { qbit q = turn(0, 45.0d); if (q) { printf("1"); } }
