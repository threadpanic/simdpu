// Grover's search: find the one input for which a question says yes.
//
//     ./a.out -n 1000
//
// There are eight inputs, 000 to 111. Trying them one by one takes four or five
// questions on average. This asks only twice, and is right about 94 times out of
// 100.
//
// The idea: ask about all inputs at the same time. That alone does not help,
// because a look would give any of the eight. So the yes is made to stand out,
// round by round, and only then do we look.

// The question. Change it, and the program finds something else.
qbit secret(qbit a, qbit b, qbit c) {
    return a && !b && c;
}

// Half a circle turns an arrow into its opposite: the same line, with a minus in
// front. No look can see a minus. But two arrows that meet later on can tell: with
// the same sign they add up, and with opposite signs they cancel.
void minus() {
    turn(0, 180.0d);
}

// From 000 to all eight inputs at once, every one with an equal share.
void spread(qbit a, qbit b, qbit c) {
    turn(a, 45.0d);
    turn(b, 45.0d);
    turn(c, 45.0d);
}

// The way back. Equal shares come together in 000 again.
void gather(qbit a, qbit b, qbit c) {
    turn(a, -45.0d);
    turn(b, -45.0d);
    turn(c, -45.0d);
}

// Give the yes a minus. Nobody looks, so nobody knows yet which one it is.
void mark(qbit a, qbit b, qbit c) {
    if (secret(a, b, c)) { minus(); }
}

// Mirror every share in the average of all eight. The seven without a minus lie just
// above the average, so they end up just below it. The marked one lies far below,
// so it jumps far above.
//
// The average is what gather brings to 000. That is why only 000 gets a minus.
void mirror(qbit a, qbit b, qbit c) {
    gather(a, b, c);
    if (!a && !b && !c) { minus(); }
    spread(a, b, c);
}

void main() {
    qbit a = 0;
    qbit b = 0;
    qbit c = 0;

    spread(a, b, c);        // the chance to see the right one: 1 in 8

    mark(a, b, c);
    mirror(a, b, c);        // now 78 in 100

    mark(a, b, c);
    mirror(a, b, c);        // now 94 in 100

    // Stop here. One more round goes past the top, and the chance drops to 33.
    putbit(look(a));
    putbit(look(b));
    putbit(look(c));
}
