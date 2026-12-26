// all(a) asks whether every lane is 1. In an 'if' nobody looks, so t follows the
// lanes: it is 1 when all coins are 1, and only then. Choose the lanes when you
// run it, for example ./a.out -simd 2 -n 1000.
void main() {
    simd qbit a = turn(0, 45.0d);
    qbit t = 0;
    if (all(a)) { turn(t, 90.0d); }
    putbit(look(a));
    putbit(look(t));
}
