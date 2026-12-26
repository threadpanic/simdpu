// Shor's algorithm: find the factors of 15, by finding a rhythm.
//
//     ./a.out -n 1000
//
// Multiply by 7 again and again, and keep only the rest after dividing by 15:
//
//     1, 7, 4, 13, 1, 7, 4, 13, 1, ...
//
// It repeats after 4 steps. That number is the period, and whoever knows it can
// find the factors. For 15 you see it at once. For a number of hundreds of digits
// nobody knows how to do it in a reasonable time without a quantum computer. The
// ones that exist today are far too small for that.
//
// WHAT THIS PROGRAM DOES AND WHAT IT DOES NOT. It finds the rhythm. The last step,
// from the period to the factors, is done by hand at the end of this page. And
// 'times_7' and 'times_4' are written for 15 only, with a trick that uses what we know
// about it.
//
// factor.qc is the whole algorithm, for any number that fits. There a number is one
// variable, and the machine does what is written out here qbit by qbit.

// ---- Small tools

// An arrow that is turned half a circle has a minus in front.
void minus() {
    turn(0, 180.0d);
}

// Turns 0 into 1 and 1 into 0, in place.
void opposite(qbit q) {
    if (q) { minus(); }
    turn(q, 90.0d);
}

// Halfway between 0 and 1, and doing it twice brings you back. A 1 also ends up
// halfway, but with a minus on one side. So it turns a difference in sign, which no
// look can see, into a difference between 0 and 1.
void half(qbit q) {
    if (q) { minus(); }
    turn(q, 45.0d);
}

void swap(qbit a, qbit b) {
    if (a) { opposite(b); }
    if (b) { opposite(a); }
    if (a) { opposite(b); }
}

// ---- Multiplying, for 15 only. The number is y8 y4 y2 y1, in binary.

// Times 2 is a shift to the left. And 16 is 1 more than 15, so a bit that falls off
// on the left comes back in on the right. Times 4 is two such steps.
void times_4(qbit y8, qbit y4, qbit y2, qbit y1) {
    swap(y8, y2);
    swap(y4, y1);
}

// 7 is 15 - 8. Times 8 is three steps to the left, or one to the right. After that,
// 15 minus a number is that number with every bit flipped.
void times_7(qbit y8, qbit y4, qbit y2, qbit y1) {
    swap(y1, y2);
    swap(y2, y4);
    swap(y4, y8);
    opposite(y8);
    opposite(y4);
    opposite(y2);
    opposite(y1);
}

// ---- From rhythm to number

// Every step x now has an arrow. Turn the arrow of each next step a little further,
// always by the same angle, and add them all up. With the wrong angle they point
// everywhere and cancel. With an angle that fits the rhythm they all line up. This
// tries eight angles at the same time.
//
// For that a plus and a minus are not enough. An arrow has to point in any direction,
// like the hand of a clock, and one extra qbit is enough to keep that direction.
//
// Books call this the quantum Fourier transform. The language also has it ready made,
// for a qunsigned: qft(x).
void find_rhythm(qbit x4, qbit x2, qbit x1, qbit hand) {
    half(x4);
    if (x4 && x2) { turn(hand, 90.0d); }
    half(x2);
    if (x4 && x1) { turn(hand, 45.0d); }
    if (x2 && x1) { turn(hand, 90.0d); }
    half(x1);
}

void main() {
    qbit x4 = turn(0, 45.0d);       // x: the steps 0 to 7, all at once
    qbit x2 = turn(0, 45.0d);
    qbit x1 = turn(0, 45.0d);

    qbit y8 = 0;                    // y: starts at 1
    qbit y4 = 0;
    qbit y2 = 0;
    qbit y1 = 1;

    // Multiply y by 7, x times. Two times 7 is times 49, and the rest of that is 4.
    // Four times 7 is times 1, so x4 has nothing to do.
    if (x1) { times_7(y8, y4, y2, y1); }
    if (x2) { times_4(y8, y4, y2, y1); }

    // Now every x is tied to its own y, and the same y comes back every 4 steps. We
    // never look at y. That it is there is enough.
    qbit hand = 0;
    find_rhythm(x4, x2, x1, hand);

    // The lowest digit has ended up in x4, so this shows the highest one first.
    putbit(look(x1));
    putbit(look(x2));
    putbit(look(x4));
}

// ---- The last step, by hand
//
// You see 000, 010, 100 or 110, each about a quarter of the time. As numbers those
// are 0, 2, 4 and 6: the angles that fit, out of 8.
//
//     2 of 8 is 1/4, and 6 of 8 is 3/4. Below the line is the period: 4.
//     4 of 8 is 1/2. That suggests 2, but 7 * 7 leaves 4 and not 1. Try again.
//     0 says nothing. Try again.
//
// With period 4, 7 * 7 * 7 * 7 - 1 can be divided by 15. That is 49 * 49 - 1, or
// 48 * 50. So the factors of 15 must be hiding in 48 and 50:
//
//     what 48 and 15 share is 3
//     what 50 and 15 share is 5
//
// And 3 * 5 is 15.
