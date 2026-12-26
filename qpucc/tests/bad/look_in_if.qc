//error: you cannot look inside an 'if' with a qbit, use 'look' instead of 'if'
void main() { qbit a = 0; if (a) { look (a) { } } }
