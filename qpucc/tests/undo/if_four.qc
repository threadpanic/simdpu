void main() {
    qbit a = turn(0, 37.0d);
    qbit b = turn(0, 64.0d);
    qbit c = turn(0, 20.0d);
    qbit d = turn(0, 51.0d);
    qbit t = turn(0, 12.0d);
    if (a) { if (b) { if (c) { if (d) { turn(t, 33.0d); } } } }
}
