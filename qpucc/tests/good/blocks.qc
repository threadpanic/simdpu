//answers: 01
void main() {
    qbit a = 1;
    if (a) { qbit c = 0; } else { qbit c = 1; }
    look (a) { qbit c = 0; putbit(look(c)); }
    qbit c = 1;
    putbit(look(c));
}
