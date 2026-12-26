//answers: 111
//lanes: 3
// Asked in an 'if', any and all leave no trace.
void main() {
    simd qbit a = turn(0, 45.0d);
    if (all(a)) { }
    if (!any(a) || all(!a)) { } else { }
    turn(a, 45.0d);
    putbit(look(a));
}
