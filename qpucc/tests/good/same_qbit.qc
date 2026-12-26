//answers: 00011 11100
void main() {
    qbit a = turn(0, 45d);
    qbit c = a && a; qbit d = a || a; qbit e = a ~~ a; qbit f = a !! a;
    putbit(look(a)); putbit(look(c)); putbit(look(d)); putbit(look(e)); putbit(look(f));
}
